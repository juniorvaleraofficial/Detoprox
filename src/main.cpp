// Detoprox CLI — dpx run | check | new | openapi | ts | version
#include <sys/stat.h>

#include <chrono>
#include <csignal>
#include <ctime>
#include <filesystem>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <thread>

#include "lsp.hpp"
#include "service.hpp"
#include "prompt.hpp"
#include "templates.hpp"

using namespace dpx;

static HttpServer* g_server = nullptr;
static void onSignal(int) { if (g_server) g_server->stop(); }

static void usage() {
  std::cout <<
R"(Detoprox )" DPX_VERSION R"( — de una descripción .dpx a una app funcionando.

Uso:
  dpx run <archivo.dpx> [--port N] [--host IP] [--db ruta] [--open] [--studio] [--token T] [--session-hours H]
        [--backup-every H] [--backup-keep N] [--trust-proxy] [--private-schema] [--cors origen]
        Levanta API REST + panel web + docs. Recarga sola al editar el .dpx.
        Con un token (--token o DPX_TOKEN) o roles/usuarios, la API exige Authorization: Bearer <token>.
  dpx studio <archivo.dpx> [--port N] [--host IP] [--db ruta] [--open]
        Arranca Detoprox Studio (editor web + diseñador visual + asistente IA + app viva en /studio).
  dpx fmt <archivo.dpx> [--write] [--check]
        Formatea el archivo .dpx de forma canónica (--write sobrescribe; --check sale con 1 si falta formatear).
  dpx lsp                            Servidor de lenguaje (LSP) por stdio JSON-RPC 2.0.
  dpx ask "<descripción>" [-o salida.dpx] [--from base.dpx]
        Genera un archivo .dpx validado usando una API OpenAI-compatible (DPX_AI_KEY, DPX_AI_URL, DPX_AI_MODEL).
  dpx audit <archivo.dpx> [--db ruta] [--limit N] [--actor u] [--action a] [--resource r] [--json]
        Consulta el registro persistente de auditoría.
  dpx backup <archivo.dpx> [destino.db]   Copia de seguridad consistente (se puede hacer con el servidor en marcha).
        Sin destino la guarda en backups/. Opciones: --keep N (conserva solo las N últimas), --check <archivo.db> (verifica una copia).
  dpx prompt                         Imprime una guía para que una IA (ChatGPT, Claude…) escriba tu .dpx a partir de una descripción.
  dpx token                          Genera un token aleatorio seguro (64 caracteres hexadecimales).
  dpx users add <nombre> <archivo.dpx> --role <rol> [--password] [--expires-days N]
        Crea un usuario y muestra su token UNA vez.
  dpx users passwd <nombre> <archivo.dpx>   Fija la contraseña con la que el usuario entra al panel (se pide sin mostrarla).
  dpx users list|token|remove ...    Ver usuarios, renovar el token (--expires-days N), o borrarlo:
        dpx users list <archivo.dpx>   ·   dpx users token <nombre> <archivo.dpx> [--expires-days N]   ·   dpx users remove <nombre> <archivo.dpx>
        Los roles se declaran en el archivo (roles a, b) y los permisos en cada modelo (access { ... }).
  dpx check <archivo.dpx> [--json]   Valida el archivo (--json: para editores y scripts).
        Con '-' lee de stdin:  dpx check - --json --name archivo.dpx
  dpx new <plantilla> [archivo]      Crea un .dpx de ejemplo (plantillas: )";
  for (auto& t : TEMPLATES) std::cout << t.name << " ";
  std::cout << R"().
  dpx openapi <archivo.dpx> [-o salida]   Genera openapi.json
  dpx ts <archivo.dpx> [-o salida]        Genera el cliente TypeScript
  dpx version | help

Ejemplo:
  dpx new facturacion mi_app.dpx && dpx studio mi_app.dpx
)";
}

static void warnExt(const std::string& file) {
  if (file.size() > 4 && file.compare(file.size() - 4, 4, ".dtp") == 0)
    std::cerr << "aviso: la extensión .dtp está en desuso; renombra '" << file << "' a .dpx (se sigue aceptando por ahora).\n";
}

static bool readFile(const std::string& p, std::string& out) {
  std::ifstream in(p, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), {});
  return true;
}

static bool loadApp(const std::string& file, App& app) {
  std::string src;
  if (!readFile(file, src)) { std::cerr << "error: no se pudo leer '" << file << "'\n"; return false; }
  try { app = parse(src, file); return true; }
  catch (const ParseError& e) { std::cerr << "error: " << e.what() << "\n"; return false; }
}

static std::string optval(int argc, char** argv, const char* flag, const std::string& def = "") {
  for (int i = 2; i < argc - 1; i++) if (!std::strcmp(argv[i], flag)) return argv[i + 1];
  return def;
}
// Primer argumento que es el archivo (acepta las opciones antes o después; "-" = stdin).
static std::string fileArg(int argc, char** argv) {
  static const char* withValue[] = {"-o", "--port", "--host", "--db", "--name", "--role", "--keep", "--check", "--session-hours", "--backup-every", "--backup-keep", "--token", "--from", "--cors", "--expires-days", "--limit", "--actor", "--action", "--resource"};
  for (int i = 2; i < argc; i++) {
    std::string a = argv[i];
    bool isValue = false;
    if (i > 2) for (auto f : withValue) if (std::string(argv[i - 1]) == f) isValue = true;
    if (isValue) continue;
    if (a == "-" || a.empty() || a[0] != '-') return a;
  }
  return "";
}
static bool hasflag(int argc, char** argv, const char* flag) {
  for (int i = 2; i < argc; i++) if (!std::strcmp(argv[i], flag)) return true;
  return false;
}

static int emit(const std::string& content, const std::string& out) {
  if (out.empty() || out == "-") { std::cout << content; return 0; }
  std::ofstream(out, std::ios::binary) << content;
  std::cerr << "✔ escrito " << out << "\n";
  return 0;
}

// Diagnósticos legibles por máquina (editores, CI): {"ok":bool,"diagnostics":[{file,line,col,message,suggestion}]}
static int checkJson(const std::string& path, const std::string& name) {
  // path "-" = leer el texto desde stdin (editores con cambios sin guardar); `name` es el nombre mostrado.
  const std::string& file = name;
  Json out = Json::obj();
  std::string src;
  auto diag = [&](int line, int col, const std::string& msg) {
    Json d = Json::obj();
    d.set("file", Json::str(file));
    d.set("line", Json::num(line));
    d.set("col", Json::num(col));
    d.set("message", Json::str(msg));
    std::string key = "¿quisiste decir '";
    size_t a = msg.find(key);
    if (a != std::string::npos) {
      a += key.size();
      size_t b = msg.find('\'', a);
      if (b != std::string::npos) d.set("suggestion", Json::str(msg.substr(a, b - a)));
    }
    Json arr = Json::arr();
    arr.push(std::move(d));
    out.set("ok", Json::boolean(false));
    out.set("diagnostics", std::move(arr));
  };
  bool okRead = path == "-" ? (src.assign(std::istreambuf_iterator<char>(std::cin), {}), true) : readFile(path, src);
  if (!okRead) diag(1, 1, "no se pudo leer el archivo");
  else {
    try {
      App app = parse(src, file);
      out.set("ok", Json::boolean(true));
      out.set("app", Json::str(app.name));
      Json ms = Json::arr();
      for (auto& m : app.models) {
        Json mj = Json::obj(), fs = Json::arr();
        mj.set("name", Json::str(m.name));
        mj.set("route", Json::str("/api/" + m.route));
        for (auto& f : m.fields) {
          Json fj = Json::obj();
          fj.set("name", Json::str(f.name));
          fj.set("type", Json::str(typeName(f.type)));
          fj.set("required", Json::boolean(f.required));
          fj.set("unique", Json::boolean(f.unique));
          if (f.computed) { fj.set("computed", Json::boolean(true)); fj.set("expr", Json::str(f.exprSrc)); }
          fs.push(std::move(fj));
        }
        mj.set("fields", std::move(fs));
        Json cs = Json::arr();
        for (auto& c : m.checks) { Json cj = Json::obj(); cj.set("rule", Json::str(c.src)); cj.set("field", Json::str(c.field)); cs.push(std::move(cj)); }
        mj.set("checks", std::move(cs));
        ms.push(std::move(mj));
      }
      out.set("models", std::move(ms));
      out.set("diagnostics", Json::arr());
    } catch (const ParseError& e) { diag(e.line, e.col, e.msg); }
  }
  std::cout << out.dump() << "\n";
  return out.find("ok")->b ? 0 : 1;
}

// Token aleatorio de 32 bytes desde la fuente criptográfica del sistema, en hexadecimal.
static bool randomToken(std::string& out) { return randomHex(32, out); }

static time_t mtime(const std::string& p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0 ? st.st_mtime : 0;
}

// ---------------- copias de seguridad ----------------
namespace fs = std::filesystem;

static std::string backupName(const std::string& dbPath) {
  std::time_t t = std::time(nullptr);
  std::tm tm{};
  dpxLocaltime(&t, &tm);
  char buf[32];
  std::strftime(buf, sizeof buf, "%Y%m%d-%H%M%S", &tm);
  std::string base = fs::path(dbPath).stem().string();
  return "backups/" + base + "-" + buf + ".db";
}

// Conserva solo las `keep` copias más recientes de esa base de datos en backups/ (el nombre lleva la fecha, así que ordenar por nombre = por fecha).
static void pruneBackups(const std::string& dbPath, int keep) {
  if (keep <= 0) return;
  std::string prefix = fs::path(dbPath).stem().string() + "-";
  std::vector<std::string> files;
  std::error_code ec;
  for (auto& e : fs::directory_iterator("backups", ec)) {
    std::string n = e.path().filename().string();
    if (n.rfind(prefix, 0) == 0 && n.size() > 3 && n.compare(n.size() - 3, 3, ".db") == 0) files.push_back(e.path().string());
  }
  std::sort(files.begin(), files.end());
  for (size_t i = 0; i + keep < files.size(); i++) fs::remove(files[i], ec);
}

// Hace la copia, la verifica y devuelve "" si todo fue bien o el motivo del fallo.
template <class Fn>
static std::string doBackup(const std::string& dest, Fn&& copy) {
  std::error_code ec;
  fs::create_directories(fs::path(dest).parent_path().empty() ? fs::path(".") : fs::path(dest).parent_path(), ec);
  if (fs::exists(dest)) return "ya existe '" + dest + "'; no se sobrescribe.";
  try { copy(dest); } catch (const std::exception& e) { fs::remove(dest, ec); return e.what(); }
  std::string chk = Database::integrityCheck(dest);
  if (chk != "ok") { return "la copia se creó pero no pasó la verificación: " + chk; }
  return "";
}

static int cmdRun(int argc, char** argv, bool forceStudio = false) {
  std::string file = fileArg(argc, argv);
  if (file.empty() || file == "-") { usage(); return 2; }
  warnExt(file);
  int port = std::atoi(optval(argc, argv, "--port", "3000").c_str());
  std::string host = optval(argc, argv, "--host", "127.0.0.1");
  if (port < 1 || port > 65535) { std::cerr << "error: puerto inválido\n"; return 2; }

  Service svc(file, optval(argc, argv, "--db"));
  bool studio = forceStudio || hasflag(argc, argv, "--studio");
  svc.setStudio(studio);
  bool trustProxy = hasflag(argc, argv, "--trust-proxy");
  if (!trustProxy) if (const char* e = std::getenv("DPX_TRUST_PROXY")) trustProxy = (std::string(e) == "1" || std::string(e) == "true");
  svc.setTrustProxy(trustProxy);
  bool privSchema = hasflag(argc, argv, "--private-schema");
  if (!privSchema) if (const char* e = std::getenv("DPX_PRIVATE_SCHEMA")) privSchema = (std::string(e) == "1" || std::string(e) == "true");
  svc.setPrivateSchema(privSchema);
  std::string cors = optval(argc, argv, "--cors");
  if (cors.empty()) if (const char* e = std::getenv("DPX_CORS")) cors = e;
  std::string err;
  std::string token = optval(argc, argv, "--token");
  if (!token.empty()) std::cerr << "aviso: --token queda visible en la lista de procesos; es más seguro usar la variable de entorno DPX_TOKEN.\n";
  if (token.empty()) if (const char* e = std::getenv("DPX_TOKEN")) token = e;
  if (!token.empty() && token.size() < 16) { std::cerr << "error: el token debe tener al menos 16 caracteres (genera uno con: dpx token).\n"; return 2; }
  svc.setToken(token);
  { std::string sh = optval(argc, argv, "--session-hours"); if (!sh.empty()) { double h = std::atof(sh.c_str()); if (h <= 0 || h > 24 * 90) { std::cerr << "error: --session-hours debe estar entre 0 y 2160 (90 días).\n"; return 2; } svc.setSessionHours(h); } }
  std::vector<std::string> log;
  if (!svc.reload(err, &log)) { std::cerr << "error: " << err << "\n"; return 1; }
  auto rt = svc.runtime();

  HttpServer srv([&](const Request& r) { return svc.handle(r); });
  if (!cors.empty()) srv.corsOrigin = cors;
  if (!srv.listen(host, port, err)) { std::cerr << "error: " << err << "\n"; return 1; }
  g_server = &srv;
  std::signal(SIGINT, onSignal);
  std::signal(SIGTERM, onSignal);

  std::string url = "http://" + (host == "0.0.0.0" ? std::string("localhost") : host) + ":" + std::to_string(port);
  std::cout << "\n  Detoprox " DPX_VERSION " — " << rt->app.name << "\n\n"
            << "  App        " << url << "/\n"
            << (studio ? "  Studio     " + url + "/studio\n" : "")
            << "  API docs   " << url << "/docs\n"
            << "  OpenAPI    " << url << "/openapi.json\n"
            << "  Cliente TS " << url << "/client.ts\n\n  Modelos:";
  for (auto& m : rt->app.models) std::cout << "  " << m.name << " → /api/" << m.route;
  std::cout << "\n  Edita '" << file << "' y la app se actualiza sola. Ctrl+C para salir.\n\n";
  for (auto& l : log) std::cout << "  · " << l << "\n";
  auto ai = svc.authInfo();
  if (ai.token) std::cout << "  🔒 Token maestro activo (equivale a admin): envía  Authorization: Bearer <token>  (el panel lo pedirá).\n";
  if (ai.users > 0) std::cout << "  🔒 " << ai.users << " usuario(s) con rol: cada uno entra con su propio token.\n";
  if (ai.access && !ai.token && ai.users == 0)
    std::cout << "  ⚠ El archivo declara permisos (roles/access) pero no hay usuarios ni token: la API rechaza TODAS las peticiones (401).\n"
              << "    Crea un usuario:  dpx users add <nombre> " << file << " --role <rol>\n";
  if (host == "0.0.0.0") {
    if (ai.required) std::cout << "  ⚠ Escuchando en todas las interfaces: los tokens viajan sin cifrar por HTTP; fuera de tu red úsalo detrás de un proxy con HTTPS.\n";
    else std::cout << "  ⚠ Escuchando en todas las interfaces SIN autenticación: usa --token o DPX_TOKEN, o declara roles y crea usuarios.\n";
  }
  if (hasflag(argc, argv, "--open")) {
    dpxOpenBrowser(url);
  }

  std::atomic<bool> watching{true};
  std::thread watcher([&] {
    time_t last = mtime(file);
    while (watching) {
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
      time_t m = mtime(file);
      if (m && m != last) {
        last = m;
        std::string e;
        std::vector<std::string> lg;
        if (svc.reload(e, &lg)) {
          std::cout << "  ↻ " << file << " recargado\n";
          for (auto& l : lg) std::cout << "  · " << l << "\n";
        } else std::cerr << "  ✖ " << e << "\n    (se mantiene la versión anterior)\n";
      }
    }
  });
  std::atomic<bool> backing{true};
  std::thread backer;
  {
    std::string be = optval(argc, argv, "--backup-every");
    if (!be.empty()) {
      double hours = std::atof(be.c_str());
      int keep = std::atoi(optval(argc, argv, "--backup-keep", "14").c_str());
      if (hours <= 0) { std::cerr << "error: --backup-every debe ser un número de horas mayor que 0 (admite decimales: 0.5 = media hora).\n"; return 2; }
      std::string dbPath = optval(argc, argv, "--db", rt->app.db);
      std::cout << "  💾 Copia de seguridad automática cada " << be << " h en backups/ (se conservan las " << keep << " últimas).\n";
      backer = std::thread([&, hours, keep, dbPath] {
        auto next = std::chrono::steady_clock::now();  // la primera copia, nada más arrancar
        while (backing) {
          if (std::chrono::steady_clock::now() >= next) {
            std::string dest = backupName(dbPath);
            std::string err = doBackup(dest, [&](const std::string& d) { svc.backupTo(d); });
            if (err.empty()) { std::cout << "  💾 copia guardada: " << dest << "\n"; pruneBackups(dbPath, keep); }
            else std::cerr << "  ✖ copia automática fallida: " << err << "\n";
            next = std::chrono::steady_clock::now() + std::chrono::milliseconds((long long)(hours * 3600 * 1000));
          }
          std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
      });
    }
  }
  srv.run();
  watching = false;
  backing = false;
  watcher.join();
  if (backer.joinable()) backer.join();
  std::cout << "\nHasta luego.\n";
  return 0;
}

static bool validUserName(const std::string& n) {
  if (n.empty() || n.size() > 40) return false;
  for (unsigned char c : n) if (!(std::isalnum(c) || c == '_' || c == '-' || c == '.')) return false;
  return true;
}

static int cmdBackup(int argc, char** argv) {
  std::string chk = optval(argc, argv, "--check");
  if (!chk.empty()) {
    std::string r = Database::integrityCheck(chk);
    if (r == "ok") { std::cout << "✔ '" << chk << "' es una base de datos íntegra.\n"; return 0; }
    std::cerr << "✖ '" << chk << "': " << r << "\n";
    return 1;
  }
  std::string file = fileArg(argc, argv);
  if (file.empty() || file == "-") { usage(); return 2; }
  warnExt(file);
  App app;
  if (!loadApp(file, app)) return 1;
  std::string dbPath = optval(argc, argv, "--db", app.db);
  if (!fs::exists(dbPath)) { std::cerr << "error: no existe la base de datos '" << dbPath << "' (¿ya has ejecutado la app alguna vez?).\n"; return 1; }
  std::string dest;
  for (int i = 2; i < argc; i++) {  // el destino es el segundo argumento que no es opción ni valor de opción
    std::string a = argv[i];
    if (a == "--db" || a == "--keep") { i++; continue; }
    if (!a.empty() && a[0] == '-') continue;
    if (a != file) { dest = a; break; }
  }
  if (dest.empty()) dest = backupName(dbPath);
  try {
    Database db(dbPath);
    std::string err = doBackup(dest, [&](const std::string& d) { db.backupTo(d); });
    if (!err.empty()) { std::cerr << "error: " << err << "\n"; return 1; }
  } catch (const std::exception& e) { std::cerr << "error: " << e.what() << "\n"; return 1; }
  std::error_code ec;
  std::cout << "✔ copia guardada en " << dest << " (" << (fs::file_size(dest, ec) / 1024) << " KiB), verificada.\n";
  std::string keep = optval(argc, argv, "--keep");
  if (!keep.empty() && dest.rfind("backups/", 0) == 0) pruneBackups(dbPath, std::atoi(keep.c_str()));
  std::cout << "  Para restaurarla: detén el servidor, guarda la base actual aparte y copia esta copia sobre '" << dbPath << "'.\n";
  return 0;
}

// Lee una contraseña sin mostrarla (delegado a platform.hpp).
static bool readSecret(const std::string& prompt, std::string& out) { return dpxReadSecret(prompt, out); }

// Guarda la contraseña de un usuario como PBKDF2-HMAC-SHA256 con sal propia.
static int setPassword(Database& db, const std::string& name, const std::string& file) {
  std::string pw;
  if (!readSecret("Contraseña para '" + name + "' (mínimo 10 caracteres): ", pw)) return 1;
  if (pw.size() < 10) { std::cerr << "error: la contraseña debe tener al menos 10 caracteres.\n"; return 2; }
  if (pw.size() > 256) { std::cerr << "error: la contraseña no puede pasar de 256 caracteres.\n"; return 2; }
  if (pw == name) { std::cerr << "error: la contraseña no puede ser igual al nombre de usuario.\n"; return 2; }
  std::string salt;
  if (!randomHex(16, salt)) { std::cerr << "error: no se pudo generar aleatoriedad criptográfica del sistema\n"; return 1; }
  if (!db.setUserPassword(name, salt, toHex(pbkdf2Sha256(pw, salt, DPX_PASS_ITERATIONS, 32)), DPX_PASS_ITERATIONS)) { std::cerr << "error: no existe el usuario '" << name << "'. Créalo antes:  dpx users add " << name << " " << file << " --role <rol>\n"; return 1; }
  std::cout << "✔ contraseña de '" << name << "' guardada (cualquier sesión abierta suya se cerró). Ya puede entrar al panel con su usuario y contraseña.\n";
  return 0;
}

// dpx users add|list|token|remove|passwd — los tokens se guardan como hash SHA-256; el token solo se muestra al crearlo o renovarlo.
static int cmdUsers(int argc, char** argv) {
  if (argc < 3) { usage(); return 2; }
  std::string sub = argv[2];
  if (sub != "add" && sub != "list" && sub != "token" && sub != "remove" && sub != "passwd") { std::cerr << "error: subcomando desconocido 'users " << sub << "'. Usa: add, list, token, passwd o remove.\n"; return 2; }
  std::string role = optval(argc, argv, "--role"), dbOpt = optval(argc, argv, "--db"), expOpt = optval(argc, argv, "--expires-days");
  std::vector<std::string> pos;
  for (int i = 3; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--role" || a == "--db" || a == "--expires-days") { i++; continue; }
    if (!a.empty() && a[0] == '-') continue;
    pos.push_back(a);
  }
  bool needName = sub != "list";
  if (pos.size() < (needName ? 2u : 1u)) {
    std::cerr << "error: faltan argumentos.\n  dpx users add <nombre> <archivo.dpx> --role <rol> [--password] [--expires-days N]\n  dpx users list <archivo.dpx>\n  dpx users token <nombre> <archivo.dpx> [--expires-days N]\n  dpx users passwd <nombre> <archivo.dpx>\n  dpx users remove <nombre> <archivo.dpx>\n";
    return 2;
  }
  long long tokenExpires = 0;
  if (!expOpt.empty()) {
    double days = std::atof(expOpt.c_str());
    if (days <= 0) { std::cerr << "error: --expires-days debe ser mayor que 0.\n"; return 2; }
    tokenExpires = (long long)std::time(nullptr) + std::max<long long>(1, (long long)(days * 86400.0));
  }
  std::string name = needName ? pos[0] : "", file = pos[needName ? 1 : 0];
  warnExt(file);
  App app;
  if (!loadApp(file, app)) return 1;
  try {
    Database db(dbOpt.empty() ? app.db : dbOpt);
    if (sub == "list") {
      auto us = db.listUsers();
      if (us.empty()) { std::cout << "No hay usuarios. Crea uno:  dpx users add <nombre> " << file << " --role <rol>\n"; return 0; }
      long long now = (long long)std::time(nullptr);
      std::cout << "  NOMBRE                ROL                   CONTRASEÑA  CADUCA        CREADO\n";
      for (auto& u : us) {
        bool known = u.role == "admin" || std::find(app.roles.begin(), app.roles.end(), u.role) != app.roles.end();
        std::string n = u.name + std::string(u.name.size() < 22 ? 22 - u.name.size() : 1, ' ');
        std::string r = u.role + (known ? "" : " (rol ya no declarado)");
        std::string expStr = "nunca";
        if (u.tokenExpires > 0) {
          if (u.tokenExpires <= now) expStr = "EXPIRADO";
          else {
            std::time_t tt = (std::time_t)u.tokenExpires;
            std::tm tm{}; dpxGmtime(&tt, &tm);
            char b[16]; std::strftime(b, sizeof b, "%Y-%m-%d", &tm);
            expStr = b;
          }
        }
        expStr += std::string(expStr.size() < 14 ? 14 - expStr.size() : 1, ' ');
        std::cout << "  " << n << r << std::string(r.size() < 22 ? 22 - r.size() : 1, ' ') << (u.hasPassword ? "sí          " : "no          ") << expStr << u.created << "\n";
      }
      return 0;
    }
    if (!validUserName(name)) { std::cerr << "error: el nombre de usuario debe tener 1–40 caracteres: letras, números, '_', '-' o '.'.\n"; return 2; }
    if (sub == "remove") {
      if (!db.removeUser(name)) { std::cerr << "error: no existe el usuario '" << name << "'.\n"; return 1; }
      std::cout << "✔ usuario '" << name << "' eliminado; su token deja de funcionar al instante.\n";
      return 0;
    }
    if (sub == "passwd") return setPassword(db, name, file);
    if (sub == "add") {
      std::vector<std::string> valid = app.roles;
      valid.push_back("admin");
      if (role.empty()) { std::cerr << "error: falta --role. Roles disponibles:"; for (auto& r : valid) std::cerr << " " << r; std::cerr << "\n"; return 2; }
      if (std::find(valid.begin(), valid.end(), role) == valid.end()) {
        std::cerr << "error: el rol '" << role << "' no está declarado en " << file << ". Roles disponibles:";
        for (auto& r : valid) std::cerr << " " << r;
        std::cerr << "\n";
        return 2;
      }
    }
    std::string tok;
    if (!randomToken(tok)) { std::cerr << "error: no se pudo generar aleatoriedad criptográfica del sistema\n"; return 1; }
    if (sub == "add") {
      if (!db.addUser(name, role, sha256Hex(tok), tokenExpires)) { std::cerr << "error: ya existe el usuario '" << name << "'. Para renovar su token:  dpx users token " << name << " " << file << "\n"; return 1; }
      std::cout << "✔ usuario '" << name << "' creado con el rol '" << role << "'.\n";
      if (hasflag(argc, argv, "--password")) { int rc = setPassword(db, name, file); if (rc != 0) return rc; }
      else std::cout << "  (Para que entre al panel con usuario y contraseña:  dpx users passwd " << name << " " << file << ")\n";
    } else {
      if (!db.setUserToken(name, sha256Hex(tok), tokenExpires)) { std::cerr << "error: no existe el usuario '" << name << "'.\n"; return 1; }
      std::cout << "✔ token de '" << name << "' renovado; el anterior deja de funcionar.\n";
    }
    std::cout << "\n  Token de acceso (se muestra UNA sola vez; guárdalo ahora):\n\n  " << tok << "\n\n"
              << "  Se envía así:  Authorization: Bearer <token>   (el panel lo pide al entrar)\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << "\n";
    return 1;
  }
}

static int cmdAudit(int argc, char** argv) {
  std::string file = fileArg(argc, argv);
  if (file.empty() || file == "-") { std::cerr << "uso: dpx audit <archivo.dpx> [--db ruta] [--limit N] [--actor u] [--action a] [--resource r] [--json]\n"; return 2; }
  warnExt(file);
  App app;
  if (!loadApp(file, app)) return 1;
  std::string dbPath = optval(argc, argv, "--db", app.db);
  long limit = std::atol(optval(argc, argv, "--limit", "50").c_str());
  if (limit < 1) limit = 50;
  if (limit > 500) limit = 500;
  std::string actor = optval(argc, argv, "--actor"), action = optval(argc, argv, "--action"), resource = optval(argc, argv, "--resource");
  try {
    Database db(dbPath);
    Json res = db.listAudit(limit, 0, actor, action, resource);
    if (hasflag(argc, argv, "--json")) { std::cout << res.dump() << "\n"; return 0; }
    const Json* data = res.find("data");
    if (!data || data->a.empty()) { std::cout << "No hay eventos de auditoría.\n"; return 0; }
    std::cout << "  FECHA (UTC)           ACTOR          ACCION           RECURSO         ID    DETALLE\n";
    for (auto& r : data->a) {
      auto pad = [](const std::string& s, size_t w) { return s + std::string(s.size() < w ? w - s.size() : 1, ' '); };
      std::string idS = r.find("record_id")->isNull() ? "—" : std::to_string((long long)r.find("record_id")->n);
      std::cout << "  " << pad(r.find("ts")->s, 22) << pad(r.find("actor")->s, 15) << pad(r.find("action")->s, 17)
                << pad(r.find("resource")->s, 16) << pad(idS, 6) << r.find("detail")->s << "\n";
    }
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "error: " << e.what() << "\n";
    return 1;
  }
}

static int cmdFmt(int argc, char** argv) {
  std::string file = fileArg(argc, argv);
  if (file.empty()) { std::cerr << "uso: dpx fmt <archivo.dpx> [--write] [--check]\n"; return 2; }
  std::string src;
  if (file == "-") src.assign(std::istreambuf_iterator<char>(std::cin), {});
  else if (!readFile(file, src)) { std::cerr << "error: no se pudo leer '" << file << "'\n"; return 1; }
  try {
    App app = parse(src, file);
    std::string formatted = formatDpx(app, src);
    parse(formatted, file);  // verificación round-trip
    if (hasflag(argc, argv, "--check")) {
      if (src == formatted) return 0;
      std::cerr << file << ": necesita formateo (ejecuta: dpx fmt " << file << " --write)\n";
      return 1;
    }
    if (hasflag(argc, argv, "--write")) {
      if (file == "-") { std::cerr << "error: --write requiere una ruta de archivo\n"; return 2; }
      std::string tmpPath = file + ".dpxtmp";
      {
        std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
        if (!out) { std::cerr << "error: no se pudo escribir '" << tmpPath << "'\n"; return 1; }
        out << formatted;
      }
      std::error_code ec;
      fs::rename(tmpPath, file, ec);
      if (ec) { fs::remove(tmpPath, ec); std::cerr << "error: no se pudo reemplazar '" << file << "'\n"; return 1; }
      std::cout << "✔ formateado " << file << "\n";
      return 0;
    }
    std::cout << formatted;
    return 0;
  } catch (const ParseError& e) {
    std::cerr << "error: " << e.what() << "\n";
    return 1;
  }
}

static int cmdAsk(int argc, char** argv) {
  std::string desc;
  for (int i = 2; i < argc; i++) {
    std::string a = argv[i];
    if (a == "-o" || a == "--from") { i++; continue; }
    if (!a.empty() && a[0] == '-') continue;
    desc += (desc.empty() ? "" : " ") + a;
  }
  if (desc.empty()) {
    std::cerr << "uso: dpx ask \"<descripción de la app>\" [-o archivo.dpx] [--from base.dpx]\n";
    return 2;
  }
  AiConfig cfg = AiConfig::fromEnv();
  if (cfg.apiKey.empty() && cfg.url.find("127.0.0.1") == std::string::npos && cfg.url.find("localhost") == std::string::npos) {
    std::cerr << "error: falta la variable de entorno DPX_AI_KEY.\n"
              << "  Configura DPX_AI_KEY (y opcionalmente DPX_AI_URL y DPX_AI_MODEL) para usar 'dpx ask',\n"
              << "  o usa la guía sin conexión:  dpx prompt > guia.md\n";
    return 2;
  }
  std::string baseSrc;
  std::string fromFile = optval(argc, argv, "--from");
  if (!fromFile.empty() && !readFile(fromFile, baseSrc)) {
    std::cerr << "error: no se pudo leer '" << fromFile << "'\n";
    return 1;
  }
  AiResult res = askAi(cfg, desc, baseSrc);
  if (!res.ok) {
    std::cerr << "error tras " << res.attempts << " intento(s): " << res.error << "\n";
    return 1;
  }
  std::string outPath = optval(argc, argv, "-o");
  if (!outPath.empty()) {
    std::ofstream out(outPath, std::ios::binary | std::ios::trunc);
    if (!out) { std::cerr << "error: no se pudo escribir '" << outPath << "'\n"; return 1; }
    out << res.code;
    std::cerr << "✔ generado y validado en " << outPath << " (" << res.attempts << " intento(s))\n";
    return 0;
  }
  std::cout << res.code;
  return 0;
}

int main(int argc, char** argv) {
  if (argc < 2) { usage(); return 0; }
  std::string cmd = argv[1];
  if (cmd == "help" || cmd == "--help" || cmd == "-h") { usage(); return 0; }
  if (cmd == "version" || cmd == "--version") { std::cout << "dpx " DPX_VERSION "\n"; return 0; }
  if (cmd == "run" || cmd == "serve") return cmdRun(argc, argv, false);
  if (cmd == "studio") return cmdRun(argc, argv, true);
  if (cmd == "fmt") return cmdFmt(argc, argv);
  if (cmd == "lsp") { LspServer lsp; return lsp.run(); }
  if (cmd == "ask") return cmdAsk(argc, argv);
  if (cmd == "audit") return cmdAudit(argc, argv);
  if (cmd == "users") return cmdUsers(argc, argv);
  if (cmd == "backup") return cmdBackup(argc, argv);
  if (cmd == "prompt") { std::cout << PROMPT_GUIDE; return 0; }
  if (cmd == "token") {
    std::string t;
    if (!randomToken(t)) { std::cerr << "error: no se pudo generar aleatoriedad criptográfica del sistema\n"; return 1; }
    std::cout << t << "\n";
    return 0;
  }

  if (cmd == "new") {
    if (argc < 3) { usage(); return 2; }
    std::string name = argv[2], file = argc > 3 ? argv[3] : name + ".dpx";
    for (auto& t : TEMPLATES) {
      if (name == t.name) {
        std::string existing;
        if (readFile(file, existing)) { std::cerr << "error: '" << file << "' ya existe; no se sobrescribe.\n"; return 1; }
        std::ofstream(file, std::ios::binary) << t.body;
        std::cout << "✔ creado " << file << "\n  Siguiente paso:  dpx run " << file << "\n";
        return 0;
      }
    }
    std::cerr << "error: plantilla '" << name << "' desconocida. Disponibles:";
    for (auto& t : TEMPLATES) std::cerr << " " << t.name;
    std::cerr << "\n";
    return 1;
  }

  if (cmd == "check" || cmd == "openapi" || cmd == "ts") {
    std::string file = fileArg(argc, argv);
    if (file.empty()) { usage(); return 2; }
    if (cmd == "check" && hasflag(argc, argv, "--json")) return checkJson(file, optval(argc, argv, "--name", file == "-" ? "<stdin>" : file));
    warnExt(file);
    App app;
    if (!loadApp(file, app)) return 1;
    if (cmd == "openapi") return emit(openapiJson(app, DPX_VERSION), optval(argc, argv, "-o"));
    if (cmd == "ts") return emit(tsClient(app, DPX_VERSION), optval(argc, argv, "-o"));
    std::cout << "✔ " << file << " es válido — app '" << app.name << "', " << app.models.size() << " modelo(s)\n";
    for (auto& m : app.models) {
      std::cout << "  " << m.name << " → /api/" << m.route << "\n";
      for (auto& c : m.checks) std::cout << "      check " << c.src << (c.field.empty() ? "" : "   [" + c.field + "]") << "\n";
      for (auto& f : m.fields) std::cout << "      " << f.name << ": " << typeName(f.type) << (f.type == Type::Ref ? " " + f.refModel : "") << (f.computed ? " = " + f.exprSrc : "") << (f.required ? " required" : "") << (f.unique ? " unique" : "") << (f.defval ? " default " + *f.defval : "") << "\n";
    }
    return 0;
  }
  std::cerr << "error: comando desconocido '" << cmd << "'\n\n";
  usage();
  return 2;
}
