// Detoprox — servidor de lenguaje (LSP) sobre stdio JSON-RPC 2.0 (`dpx lsp`).
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "dtp.hpp"
#include "fmt.hpp"
#include "json.hpp"
#include "platform.hpp"
#include "version.hpp"

namespace dpx {

class LspServer {
 public:
  int run() {
    dpxSetBinaryStdio();
    bool shutdownRequested = false;
    for (;;) {
      std::string payload;
      if (!readMessage(payload)) break;
      Json msg;
      try { msg = Json::parse(payload); }
      catch (...) { continue; }
      if (msg.kind != Json::Obj) continue;
      const Json* methodJ = msg.find("method");
      const Json* idJ = msg.find("id");
      const Json* paramsJ = msg.find("params");
      if (!methodJ || methodJ->kind != Json::Str) continue;
      const std::string& method = methodJ->s;

      if (method == "initialize") {
        Json caps = Json::obj();
        caps.set("textDocumentSync", Json::num(1));  // Full sync
        Json comp = Json::obj();
        Json triggers = Json::arr();
        for (const char* t : {" ", ":", "(", "\""}) triggers.push(Json::str(t));
        comp.set("triggerCharacters", std::move(triggers));
        caps.set("completionProvider", std::move(comp));
        caps.set("hoverProvider", Json::boolean(true));
        caps.set("definitionProvider", Json::boolean(true));
        caps.set("documentFormattingProvider", Json::boolean(true));

        Json info = Json::obj();
        info.set("name", Json::str("detoprox-lsp"));
        info.set("version", Json::str(DPX_VERSION));

        Json res = Json::obj();
        res.set("capabilities", std::move(caps));
        res.set("serverInfo", std::move(info));
        reply(idJ, std::move(res));
      } else if (method == "initialized") {
        // Sin respuesta
      } else if (method == "shutdown") {
        shutdownRequested = true;
        reply(idJ, Json::null());
      } else if (method == "exit") {
        return shutdownRequested ? 0 : 1;
      } else if (method == "textDocument/didOpen" && paramsJ) {
        if (const Json* td = paramsJ->find("textDocument")) {
          const Json* uri = td->find("uri");
          const Json* text = td->find("text");
          if (uri && uri->kind == Json::Str && text && text->kind == Json::Str) {
            docs_[uri->s] = text->s;
            publishDiagnostics(uri->s, text->s);
          }
        }
      } else if (method == "textDocument/didChange" && paramsJ) {
        const Json* td = paramsJ->find("textDocument");
        const Json* changes = paramsJ->find("contentChanges");
        if (td && changes && changes->kind == Json::Arr && !changes->a.empty()) {
          const Json* uri = td->find("uri");
          const Json* text = changes->a.back().find("text");
          if (uri && uri->kind == Json::Str && text && text->kind == Json::Str) {
            docs_[uri->s] = text->s;
            publishDiagnostics(uri->s, text->s);
          }
        }
      } else if (method == "textDocument/didSave" && paramsJ) {
        if (const Json* td = paramsJ->find("textDocument")) {
          const Json* uri = td->find("uri");
          if (uri && uri->kind == Json::Str) {
            if (const Json* text = paramsJ->find("text")) {
              if (text->kind == Json::Str) docs_[uri->s] = text->s;
            }
            auto it = docs_.find(uri->s);
            if (it != docs_.end()) publishDiagnostics(uri->s, it->second);
          }
        }
      } else if (method == "textDocument/didClose" && paramsJ) {
        if (const Json* td = paramsJ->find("textDocument")) {
          if (const Json* uri = td->find("uri")) {
            if (uri->kind == Json::Str) {
              docs_.erase(uri->s);
              sendDiagnostics(uri->s, Json::arr());
            }
          }
        }
      } else if (method == "textDocument/completion" && paramsJ) {
        reply(idJ, handleCompletion(*paramsJ));
      } else if (method == "textDocument/hover" && paramsJ) {
        reply(idJ, handleHover(*paramsJ));
      } else if (method == "textDocument/definition" && paramsJ) {
        reply(idJ, handleDefinition(*paramsJ));
      } else if (method == "textDocument/formatting" && paramsJ) {
        reply(idJ, handleFormatting(*paramsJ));
      } else if (idJ) {
        replyError(idJ, -32601, "método no soportado: " + method);
      }
    }
    return 0;
  }

 private:
  std::map<std::string, std::string> docs_;

  static bool readMessage(std::string& body) {
    size_t contentLength = 0;
    std::string line;
    bool gotHeader = false;
    while (std::getline(std::cin, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (line.empty()) {
        if (gotHeader) break;
        continue;
      }
      gotHeader = true;
      std::string low = line;
      for (auto& c : low) c = (char)std::tolower((unsigned char)c);
      const std::string key = "content-length:";
      if (low.rfind(key, 0) == 0) {
        contentLength = (size_t)std::strtoull(low.c_str() + key.size(), nullptr, 10);
      }
    }
    if (!gotHeader || contentLength == 0 || contentLength > (16u << 20)) return false;
    body.resize(contentLength);
    std::cin.read(&body[0], (std::streamsize)contentLength);
    return (size_t)std::cin.gcount() == contentLength;
  }

  static void sendJson(const Json& j) {
    std::string s = j.dump();
    std::cout << "Content-Length: " << s.size() << "\r\n\r\n" << s;
    std::cout.flush();
  }
  static void reply(const Json* id, Json result) {
    if (!id) return;
    Json o = Json::obj();
    o.set("jsonrpc", Json::str("2.0"));
    o.set("id", *id);
    o.set("result", std::move(result));
    sendJson(o);
  }
  static void replyError(const Json* id, int code, const std::string& message) {
    if (!id) return;
    Json o = Json::obj(), e = Json::obj();
    e.set("code", Json::num((double)code));
    e.set("message", Json::str(message));
    o.set("jsonrpc", Json::str("2.0"));
    o.set("id", *id);
    o.set("error", std::move(e));
    sendJson(o);
  }
  static void sendDiagnostics(const std::string& uri, Json diags) {
    Json o = Json::obj(), p = Json::obj();
    p.set("uri", Json::str(uri));
    p.set("diagnostics", std::move(diags));
    o.set("jsonrpc", Json::str("2.0"));
    o.set("method", Json::str("textDocument/publishDiagnostics"));
    o.set("params", std::move(p));
    sendJson(o);
  }

  static Json mkRange(int l1, int c1, int l2, int c2) {
    Json r = Json::obj(), s = Json::obj(), e = Json::obj();
    s.set("line", Json::num((double)std::max(0, l1)));
    s.set("character", Json::num((double)std::max(0, c1)));
    e.set("line", Json::num((double)std::max(0, l2)));
    e.set("character", Json::num((double)std::max(0, c2)));
    r.set("start", std::move(s));
    r.set("end", std::move(e));
    return r;
  }

  static void publishDiagnostics(const std::string& uri, const std::string& text) {
    Json diags = Json::arr();
    try {
      parse(text, uri);
    } catch (const ParseError& e) {
      int l = std::max(0, e.line - 1);
      int c = std::max(0, e.col - 1);
      Json d = Json::obj();
      d.set("range", mkRange(l, c, l, c + 1));
      d.set("severity", Json::num(1));  // Error
      d.set("source", Json::str("dpx"));
      d.set("message", Json::str(e.msg));
      diags.push(std::move(d));
    }
    sendDiagnostics(uri, std::move(diags));
  }

  static std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    std::string l;
    while (std::getline(in, l)) {
      if (!l.empty() && l.back() == '\r') l.pop_back();
      out.push_back(l);
    }
    if (!text.empty() && text.back() == '\n') out.push_back("");
    return out;
  }

  static std::string wordAt(const std::string& line, int col, int& start, int& end) {
    start = end = col;
    auto isW = [](unsigned char c) { return std::isalnum(c) || c == '_'; };
    int n = (int)line.size();
    if (col < 0) return "";
    int p = std::min(col, n);
    if (p == n && p > 0 && isW((unsigned char)line[p - 1])) p--;
    if (p < n && !isW((unsigned char)line[p]) && p > 0 && isW((unsigned char)line[p - 1])) p--;
    if (p >= n || !isW((unsigned char)line[p])) return "";
    start = p;
    end = p;
    while (start > 0 && isW((unsigned char)line[start - 1])) start--;
    while (end < n && isW((unsigned char)line[end])) end++;
    return line.substr((size_t)start, (size_t)(end - start));
  }

  static bool extractDocPos(const Json& params, const std::map<std::string, std::string>& docs, std::string& uri, std::string& text, int& line, int& col) {
    const Json* td = params.find("textDocument");
    const Json* pos = params.find("position");
    if (!td) return false;
    const Json* u = td->find("uri");
    if (!u || u->kind != Json::Str) return false;
    uri = u->s;
    auto it = docs.find(uri);
    if (it == docs.end()) return false;
    text = it->second;
    if (pos) {
      if (const Json* l = pos->find("line")) line = (int)l->n;
      if (const Json* c = pos->find("character")) col = (int)c->n;
    }
    return true;
  }

  static std::vector<std::string> modelNames(const std::string& text) {
    std::vector<std::string> out;
    auto lines = splitLines(text);
    for (auto& l : lines) {
      size_t p = l.find_first_not_of(" \t");
      if (p == std::string::npos || l.compare(p, 6, "model ") != 0) continue;
      size_t s = l.find_first_not_of(" \t", p + 6);
      if (s == std::string::npos) continue;
      size_t e = s;
      while (e < l.size() && (std::isalnum((unsigned char)l[e]) || l[e] == '_')) e++;
      if (e > s) out.push_back(l.substr(s, e - s));
    }
    return out;
  }

  Json handleCompletion(const Json& params) {
    std::string uri, text;
    int line = 0, col = 0;
    if (!extractDocPos(params, docs_, uri, text, line, col)) return Json::arr();
    auto lines = splitLines(text);
    std::string cur = (line >= 0 && line < (int)lines.size()) ? lines[(size_t)line] : "";
    std::string prefix = cur.substr(0, (size_t)std::max(0, std::min(col, (int)cur.size())));
    Json items = Json::arr();
    auto add = [&](const std::string& label, int kind, const std::string& detail) {
      Json it = Json::obj();
      it.set("label", Json::str(label));
      it.set("kind", Json::num((double)kind));
      it.set("detail", Json::str(detail));
      items.push(std::move(it));
    };
    if (prefix.find("on_delete ") != std::string::npos && prefix.find("on_delete cascade") == std::string::npos &&
        prefix.find("on_delete set_null") == std::string::npos && prefix.find("on_delete restrict") == std::string::npos) {
      for (const char* m : {"cascade", "set_null", "restrict"}) add(m, 12, "acción on_delete");
      return items;
    }
    if (prefix.find("ref ") != std::string::npos && prefix.find(':') < prefix.find("ref ")) {
      for (auto& mn : modelNames(text)) add(mn, 7, "modelo");
      return items;
    }
    if (prefix.find(':') != std::string::npos && prefix.find('=') == std::string::npos) {
      std::string after = prefix.substr(prefix.find(':') + 1);
      size_t ns = after.find_first_not_of(" \t");
      if (ns == std::string::npos || after.find(' ', ns) == std::string::npos) {
        for (const char* t : {"int", "text", "decimal", "bool", "date", "datetime", "enum", "ref"}) add(t, 25, "tipo Detoprox");
        return items;
      }
      for (const char* a : {"required", "unique", "owner", "default", "min", "max", "minlen", "maxlen", "check", "on_delete"}) add(a, 10, "anotación");
      for (auto& fn : detail::fnNames()) add(fn, 3, "función");
      return items;
    }
    for (const char* k : {"app", "db", "roles", "model", "flow", "access", "unique", "no_overlap", "max_count", "max_sum", "check", "read", "create", "update", "delete", "enter", "own", "owner", "per", "ignoring", "on", "set", "require", "message", "any", "admin"})
      add(k, 14, "palabra clave Detoprox");
    for (auto& fn : detail::fnNames()) add(fn, 3, "función");
    return items;
  }

  Json handleHover(const Json& params) {
    std::string uri, text;
    int line = 0, col = 0;
    if (!extractDocPos(params, docs_, uri, text, line, col)) return Json::null();
    auto lines = splitLines(text);
    if (line < 0 || line >= (int)lines.size()) return Json::null();
    int s = 0, e = 0;
    std::string w = wordAt(lines[(size_t)line], col, s, e);
    if (w.empty()) return Json::null();
    static const std::map<std::string, std::string> docsMap = {
        {"app", "**app Nombre** — Nombre de la aplicación."},
        {"db", "**db \"archivo.db\"** — Ruta de la base SQLite."},
        {"roles", "**roles a, b** — Declara roles (admin existe siempre)."},
        {"model", "**model Nombre { ... }** — Declara una tabla y recurso REST."},
        {"int", "**int** — Número entero."},
        {"text", "**text** — Cadena de texto UTF-8."},
        {"decimal", "**decimal** — Número decimal (precios, medidas)."},
        {"bool", "**bool** — Booleano (`true` / `false`)."},
        {"date", "**date** — Fecha ISO `AAAA-MM-DD`."},
        {"datetime", "**datetime** — Fecha y hora ISO 8601."},
        {"enum", "**enum(\"a\", \"b\")** — Lista cerrada de valores."},
        {"ref", "**ref Modelo** — Relación por clave foránea."},
        {"on_delete", "**on_delete restrict | cascade | set_null** — Acción transaccional al borrar el registro referenciado."},
        {"required", "**required** — Campo obligatorio."},
        {"unique", "**unique** — Valor único o restricción compuesta `unique (a, b)`."},
        {"owner", "**owner** — Marca un campo `text` como propietario del registro (se asigna automáticamente al usuario actual)."},
        {"own", "**read|update|delete own rol** — Limita el permiso de ese rol a sus propios registros (según el campo `owner`)."},
        {"default", "**default valor** — Valor por defecto al crear."},
        {"flow", "**flow campo { a -> b }** — Flujo de estados sobre un `enum` con `default`."},
        {"require", "**on [desde ->] estado require cond [message \"...\"]** — Condición obligatoria para permitir una transición de `flow`."},
        {"access", "**access { read|create|update|delete|enter ... }** — Permisos por rol (incluye `own`)."},
        {"no_overlap", "**no_overlap inicio, fin [per ...] [ignoring ...]** — Impide rangos `[inicio, fin)` solapados."},
        {"max_count", "**max_count N [per ...] [ignoring ...] [message \"...\"]** — Limita el número de registros por grupo."},
        {"max_sum", "**max_sum campo, N [per ...] [ignoring ...] [message \"...\"]** — Limita la suma de un campo numérico por grupo."},
        {"check", "**check expr [message \"...\"]** — Regla de validación del registro."},
        {"child_count", "**child_count(ModeloHijo[, campo_ref]) → número** — Cuenta registros hijos que referencian a este registro."},
        {"child_sum", "**child_sum(ModeloHijo, campo_num[, campo_ref]) → número** — Suma un campo numérico de registros hijos."},
        {"now", "**now() → texto** — Fecha y hora UTC ISO 8601."},
        {"today", "**today() → texto** — Fecha UTC `AAAA-MM-DD`."},
        {"days_between", "**days_between(fecha1, fecha2) → número** — Días entre dos fechas ISO."},
        {"coalesce", "**coalesce(valor, respaldo)** — Devuelve `valor` si no está vacío; si no, `respaldo`."},
        {"trim", "**trim(texto) → texto** — Quita espacios y saltos en ambos extremos."},
        {"endswith", "**endswith(texto, sufijo) → bool** — Comprueba si termina con el sufijo."},
        {"startswith", "**startswith(texto, prefijo) → bool** — Comprueba si empieza con el prefijo."},
        {"contains", "**contains(texto, parte) → bool** — Comprueba si contiene la subcadena."},
        {"round", "**round(num[, dec]) → número** — Redondea a `dec` decimales."},
        {"len", "**len(texto) → número** — Cantidad de caracteres UTF-8."},
    };
    auto it = docsMap.find(w);
    if (it == docsMap.end()) return Json::null();
    Json contents = Json::obj();
    contents.set("kind", Json::str("markdown"));
    contents.set("value", Json::str(it->second));
    Json res = Json::obj();
    res.set("contents", std::move(contents));
    res.set("range", mkRange(line, s, line, e));
    return res;
  }

  Json handleDefinition(const Json& params) {
    std::string uri, text;
    int line = 0, col = 0;
    if (!extractDocPos(params, docs_, uri, text, line, col)) return Json::null();
    auto lines = splitLines(text);
    if (line < 0 || line >= (int)lines.size()) return Json::null();
    int s = 0, e = 0;
    std::string w = wordAt(lines[(size_t)line], col, s, e);
    if (w.empty()) return Json::null();
    // 1. Buscar declaración de `model <w>`
    for (int i = 0; i < (int)lines.size(); i++) {
      const std::string& l = lines[(size_t)i];
      size_t p = l.find_first_not_of(" \t");
      if (p == std::string::npos || l.compare(p, 6, "model ") != 0) continue;
      size_t ns = l.find_first_not_of(" \t", p + 6);
      if (ns == std::string::npos) continue;
      size_t ne = ns;
      while (ne < l.size() && (std::isalnum((unsigned char)l[ne]) || l[ne] == '_')) ne++;
      if (l.substr(ns, ne - ns) == w) {
        Json loc = Json::obj();
        loc.set("uri", Json::str(uri));
        loc.set("range", mkRange(i, (int)ns, i, (int)ne));
        return loc;
      }
    }
    // 2. Buscar declaración del campo `<w>:` dentro del modelo actual
    int mStart = 0, mEnd = (int)lines.size() - 1;
    for (int i = line; i >= 0; i--) {
      size_t p = lines[(size_t)i].find_first_not_of(" \t");
      if (p != std::string::npos && lines[(size_t)i].compare(p, 6, "model ") == 0) { mStart = i; break; }
    }
    for (int i = mStart + 1; i < (int)lines.size(); i++) {
      size_t p = lines[(size_t)i].find_first_not_of(" \t");
      if (p != std::string::npos && lines[(size_t)i].compare(p, 6, "model ") == 0) { mEnd = i - 1; break; }
    }
    for (int i = mStart + 1; i <= mEnd; i++) {
      const std::string& l = lines[(size_t)i];
      size_t p = l.find_first_not_of(" \t");
      if (p == std::string::npos) continue;
      size_t ne = p;
      while (ne < l.size() && (std::isalnum((unsigned char)l[ne]) || l[ne] == '_')) ne++;
      if (ne > p && l.substr(p, ne - p) == w) {
        size_t colPos = l.find_first_not_of(" \t", ne);
        if (colPos != std::string::npos && l[colPos] == ':') {
          Json loc = Json::obj();
          loc.set("uri", Json::str(uri));
          loc.set("range", mkRange(i, (int)p, i, (int)ne));
          return loc;
        }
      }
    }
    return Json::null();
  }

  Json handleFormatting(const Json& params) {
    std::string uri, text;
    int line = 0, col = 0;
    if (!extractDocPos(params, docs_, uri, text, line, col)) return Json::arr();
    try {
      App app = parse(text, uri);
      std::string formatted = formatDpx(app, text);
      auto lines = splitLines(text);
      int endLine = std::max(0, (int)lines.size() - 1);
      int endCol = lines.empty() ? 0 : (int)lines.back().size();
      if (!text.empty() && text.back() == '\n') { endLine = (int)lines.size(); endCol = 0; }
      Json edit = Json::obj();
      edit.set("range", mkRange(0, 0, endLine, endCol));
      edit.set("newText", Json::str(formatted));
      Json arr = Json::arr();
      arr.push(std::move(edit));
      return arr;
    } catch (...) {
      return Json::arr();
    }
  }
};

}  // namespace dpx
