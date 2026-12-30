// Detoprox — cliente de IA (`dpx ask` y Studio IA) compatible con el formato OpenAI Chat Completions.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "dtp.hpp"
#include "json.hpp"
#include "platform.hpp"
#include "prompt.hpp"
#include "rand.hpp"

namespace dpx {

struct AiConfig {
  std::string apiKey;
  std::string url = "https://api.openai.com/v1/chat/completions";
  std::string model = "gpt-4o-mini";
  static AiConfig fromEnv() {
    AiConfig c;
    if (const char* k = std::getenv("DPX_AI_KEY")) c.apiKey = k;
    if (const char* u = std::getenv("DPX_AI_URL")) if (*u) c.url = u;
    if (const char* m = std::getenv("DPX_AI_MODEL")) if (*m) c.model = m;
    return c;
  }
};

struct AiResult {
  bool ok = false;
  std::string code;
  std::string error;
  int attempts = 0;
};

namespace detail {
// Extrae el primer bloque ```dpx ... ``` o ``` ... ```; si no hay bloque cercado, devuelve el texto recortado.
inline std::string extractDpxBlock(const std::string& content) {
  auto findFence = [&](const std::string& tag) -> std::string {
    size_t a = content.find(tag);
    if (a == std::string::npos) return "";
    size_t nl = content.find('\n', a);
    if (nl == std::string::npos) return "";
    size_t b = content.find("```", nl + 1);
    if (b == std::string::npos) return "";
    return content.substr(nl + 1, b - nl - 1);
  };
  std::string s = findFence("```dpx");
  if (s.empty()) s = findFence("```dtp");
  if (s.empty()) s = findFence("```");
  if (s.empty()) s = content;
  size_t st = s.find_first_not_of(" \t\r\n");
  if (st == std::string::npos) return "";
  size_t en = s.find_last_not_of(" \t\r\n");
  return s.substr(st, en - st + 1) + "\n";
}

// Escape seguro para argumento de línea de comandos (POSIX y Windows).
inline std::string shellArg(const std::string& s) {
#ifdef _WIN32
  std::string o = "\"";
  for (char c : s) {
    if (c == '"') o += "\\\"";
    else o += c;
  }
  o += "\"";
  return o;
#else
  std::string o = "'";
  for (char c : s) {
    if (c == '\'') o += "'\\''";
    else o += c;
  }
  o += "'";
  return o;
#endif
}

// Ejecuta una petición POST JSON usando curl con archivos temporales (evita fugas de clave y problemas de escape).
inline bool httpPostJson(const std::string& url, const std::string& apiKey, const std::string& jsonBody, std::string& respBody, std::string& err) {
  if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) {
    err = "DPX_AI_URL debe empezar por https:// o http://";
    return false;
  }
  std::string rnd;
  if (!randomHex(8, rnd)) rnd = std::to_string((unsigned long long)std::time(nullptr));
  namespace fs = std::filesystem;
  fs::path tmp = fs::temp_directory_path();
  fs::path reqFile = tmp / ("dpx_ai_req_" + rnd + ".json");
  fs::path hdrFile = tmp / ("dpx_ai_hdr_" + rnd + ".txt");
  fs::path outFile = tmp / ("dpx_ai_out_" + rnd + ".json");
  auto cleanup = [&]() {
    std::error_code ec;
    fs::remove(reqFile, ec);
    fs::remove(hdrFile, ec);
    fs::remove(outFile, ec);
  };
  {
    std::ofstream f(reqFile, std::ios::binary);
    if (!f) { err = "no se pudo crear el archivo temporal para la petición de IA"; return false; }
    f << jsonBody;
  }
  {
    std::ofstream f(hdrFile, std::ios::binary);
    if (!f) { cleanup(); err = "no se pudo crear el archivo de cabeceras"; return false; }
    f << "Content-Type: application/json\n";
    if (!apiKey.empty()) f << "Authorization: Bearer " << apiKey << "\n";
  }
  std::string cmd = "curl -sS --max-time 60 -X POST"
                    " -H " + shellArg("@" + hdrFile.string()) +
                    " --data-binary " + shellArg("@" + reqFile.string()) +
                    " -o " + shellArg(outFile.string()) +
                    " -w \"%{http_code}\" " + shellArg(url);
#ifdef _WIN32
  FILE* pipe = _popen(cmd.c_str(), "r");
#else
  FILE* pipe = popen(cmd.c_str(), "r");
#endif
  if (!pipe) { cleanup(); err = "no se pudo ejecutar 'curl'"; return false; }
  std::string codeStr;
  char buf[64];
  while (std::fgets(buf, sizeof buf, pipe)) codeStr += buf;
#ifdef _WIN32
  int rc = _pclose(pipe);
#else
  int rc = pclose(pipe);
#endif
  {
    std::ifstream in(outFile, std::ios::binary);
    if (in) { std::ostringstream ss; ss << in.rdbuf(); respBody = ss.str(); }
  }
  cleanup();
  if (rc != 0) {
    err = "falló la llamada HTTP a la IA (¿está instalado curl y hay conexión?): código " + std::to_string(rc);
    return false;
  }
  int status = std::atoi(codeStr.c_str());
  if (status < 200 || status >= 300) {
    err = "la API de IA respondió HTTP " + std::to_string(status);
    try {
      Json ej = Json::parse(respBody);
      if (const Json* e = ej.find("error")) {
        if (const Json* m = e->find("message")) if (m->kind == Json::Str) err += ": " + m->s;
      }
    } catch (...) {}
    return false;
  }
  return true;
}
}  // namespace detail

// Llama a un modelo OpenAI-compatible y valida el resultado con dpx::parse. Reintenta hasta `maxAttempts` veces enviando el error exacto.
inline AiResult askAi(const AiConfig& cfg, const std::string& prompt, const std::string& currentSource = "", int maxAttempts = 3) {
  AiResult res;
  if (cfg.apiKey.empty() && cfg.url.find("127.0.0.1") == std::string::npos && cfg.url.find("localhost") == std::string::npos) {
    res.error = "falta la variable de entorno DPX_AI_KEY";
    return res;
  }
  Json messages = Json::arr();
  auto pushMsg = [&](const std::string& role, const std::string& content) {
    Json m = Json::obj();
    m.set("role", Json::str(role));
    m.set("content", Json::str(content));
    messages.push(std::move(m));
  };
  pushMsg("system", std::string(PROMPT_GUIDE) + "\n\nResponde únicamente con un bloque ```dpx válido y completo.");
  std::string userMsg = prompt;
  if (!currentSource.empty()) {
    userMsg = "Archivo .dpx actual:\n```dpx\n" + currentSource + "\n```\n\nSolicitud del usuario:\n" + prompt;
  }
  pushMsg("user", userMsg);

  for (int attempt = 1; attempt <= maxAttempts; attempt++) {
    res.attempts = attempt;
    Json payload = Json::obj();
    payload.set("model", Json::str(cfg.model));
    payload.set("messages", messages);
    payload.set("temperature", Json::num(0.2));

    std::string respBody, httpErr;
    if (!detail::httpPostJson(cfg.url, cfg.apiKey, payload.dump(), respBody, httpErr)) {
      res.error = httpErr;
      return res;
    }
    std::string content;
    try {
      Json rj = Json::parse(respBody);
      const Json* choices = rj.find("choices");
      if (choices && choices->kind == Json::Arr && !choices->a.empty()) {
        if (const Json* msg = choices->a[0].find("message")) {
          if (const Json* c = msg->find("content")) if (c->kind == Json::Str) content = c->s;
        }
      }
    } catch (const std::exception& e) {
      res.error = std::string("respuesta JSON inválida de la IA: ") + e.what();
      return res;
    }
    if (content.empty()) {
      res.error = "la IA devolvió una respuesta vacía";
      return res;
    }
    std::string code = detail::extractDpxBlock(content);
    try {
      parse(code, "ai.dpx");
      res.ok = true;
      res.code = code;
      res.error.clear();
      return res;
    } catch (const ParseError& e) {
      res.code = code;
      res.error = e.what();
      pushMsg("assistant", content);
      pushMsg("user", "El archivo .dpx anterior tiene este error de Detoprox:\n" + std::string(e.what()) + "\nCorrígelo y devuelve únicamente el bloque ```dpx completo y válido.");
    }
  }
  return res;
}

}  // namespace dpx
