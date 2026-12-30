// Detoprox — servicio: enruta peticiones, valida y ejecuta el CRUD generado desde el AST.
#pragma once
#include <cerrno>
#include <cmath>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>

#include "ai.hpp"
#include "db.hpp"
#include "dtp.hpp"
#include "fmt.hpp"
#include "gen.hpp"
#include "http.hpp"
#include "rand.hpp"
#include "sha256.hpp"
#include "studio.hpp"
#include "version.hpp"
#include "web.hpp"

// Coste de PBKDF2 para las contraseñas (≈0,1 s por comprobación): frena los ataques de fuerza bruta si se filtra la base de datos.
static const unsigned DPX_PASS_ITERATIONS = 120000;

namespace dpx {

struct Runtime {
  App app;
  std::string openapi, ts, schema;
  unsigned long long version = 0;
};

// Quién hace la petición: el token maestro (DPX_TOKEN, equivale a admin) o un usuario con rol.
struct Identity {
  bool authed = false, super = false, session = false;
  std::string name, role;
};

class Service {
 public:
  Service(std::string file, std::string dbOverride) : file_(std::move(file)), dbOverride_(std::move(dbOverride)) {}

  // Lee, valida y aplica el .dpx. En caso de error conserva la versión anterior.
  bool reload(std::string& err, std::vector<std::string>* log = nullptr) {
    try {
      std::ifstream in(file_, std::ios::binary);
      if (!in) throw std::runtime_error("no se pudo leer '" + file_ + "'");
      std::stringstream ss;
      ss << in.rdbuf();
      auto rt = std::make_shared<Runtime>();
      rt->app = parse(ss.str(), file_);
      if (!db_) db_.reset(new Database(dbOverride_.empty() ? rt->app.db : dbOverride_));
      db_->migrate(rt->app, log);
      std::lock_guard<std::mutex> g(mu_);
      rt->version = (rt_ ? rt_->version : 0) + 1;
      rt->openapi = openapiJson(rt->app, DPX_VERSION);
      rt->ts = tsClient(rt->app, DPX_VERSION);
      rt->schema = schemaJson(rt->app, rt->version).dump();
      rt_ = rt;
      lastError_.clear();
      return true;
    } catch (const std::exception& e) {
      err = e.what();
      std::lock_guard<std::mutex> g(mu_);
      lastError_ = err;
      return false;
    }
  }

  // Si hay token, toda la API (/api/*) exige `Authorization: Bearer <token>`. El panel, /docs, /openapi.json y /health son públicos
  // (no contienen datos). Es un secreto compartido: úsalo con HTTPS (proxy) si sale de tu máquina.
  void setToken(std::string t) { token_ = std::move(t); }
  void setSessionHours(double h) { if (h > 0) sessionTtl_ = (long long)(h * 3600); }
  void setStudio(bool on) { studioEnabled_ = on; }
  void setTrustProxy(bool on) { trustProxy_ = on; }
  void setPrivateSchema(bool on) { privateSchema_ = on; }
  bool hasToken() const { return !token_.empty(); }
  void backupTo(const std::string& dest) { if (db_) db_->backupTo(dest); }

  struct AuthInfo { bool required = false, token = false, access = false; size_t users = 0; };
  AuthInfo authInfo() {
    AuthInfo a;
    auto rt = runtime();
    a.token = !token_.empty();
    a.users = db_ ? db_->listUsers().size() : 0;
    if (rt) {
      for (auto& m : rt->app.models) if (m.access.declared) a.access = true;
      a.required = authRequired(rt->app);
    }
    return a;
  }

  std::shared_ptr<const Runtime> runtime() {
    std::lock_guard<std::mutex> g(mu_);
    return rt_;
  }

  Response handle(const Request& rq) {
    auto rt = runtime();
    if (!rt) return fail(503, "not_ready", "el servicio aún no está listo");
    if (rq.method == "OPTIONS") { Response r; r.status = 204; r.body = ""; return r; }
    const std::string& p = rq.path;

    if (p == "/studio") {
      if (!studioEnabled_) return fail(404, "not_found", "ruta no encontrada");
      if (rq.method != "GET") return notAllowed("GET");
      Response r; r.ctype = "text/html; charset=utf-8"; r.body = STUDIO_HTML;
      r.headers.push_back({"Cache-Control", "no-cache"});
      return r;
    }
    if (p.rfind("/_studio/", 0) == 0) {
      if (!studioEnabled_) return fail(404, "not_found", "ruta no encontrada");
      return handleStudio(rt->app, rq);
    }

    if (p == "/_login") return login(rq);
    if (p == "/_logout") {  // cierra la sesión (si el token es de sesión); siempre 204
      if (rq.method != "POST") return notAllowed("POST");
      Identity w = authenticate(rq);
      auto it = rq.headers.find("authorization");
      if (db_ && it != rq.headers.end() && it->second.compare(0, 7, "Bearer ") == 0 && it->second.size() > 7) {
        db_->deleteSession(sha256Hex(it->second.substr(7)));
        if (w.authed) db_->logAudit(w.name, w.role, clientIp(rq), "logout", "_session", 0, "");
      }
      Response r; r.status = 204; return r;
    }
    Identity who;
    bool authReq = authRequired(rt->app);
    bool isSchemaRoute = (p == "/openapi.json" || p == "/client.ts" || p == "/_schema");
    bool needAuth = (p.rfind("/api/", 0) == 0 || p == "/_me" || p == "/_password" || (privateSchema_ && isSchemaRoute));
    if (needAuth) {
      who = authenticate(rq);
      if (authReq && !who.authed) {
        Response r = fail(401, "unauthorized", "se requiere un token válido: cabecera Authorization: Bearer <token>");
        r.headers.push_back({"WWW-Authenticate", "Bearer"});
        return r;
      }
    }
    if (p == "/_password") return changePassword(rq, who);

    if (p == "/" || p == "/docs") {
      if (rq.method != "GET") return notAllowed("GET");
      Response r; r.ctype = "text/html; charset=utf-8"; r.body = p == "/" ? UI_HTML : DOCS_HTML;
      r.headers.push_back({"Cache-Control", "no-cache"});
      return r;
    }
    if (p == "/openapi.json") { Response r; r.body = rt->openapi; return r; }
    if (p == "/client.ts") { Response r; r.ctype = "text/plain; charset=utf-8"; r.body = rt->ts; return r; }
    if (p == "/_schema") { Response r; r.body = rt->schema; return r; }
    if (p == "/health") { Response r; r.body = "{\"status\":\"ok\",\"version\":\"" DPX_VERSION "\"}"; return r; }
    if (p == "/favicon.ico") { Response r; r.status = 204; r.body = ""; return r; }
    if (p == "/_status") {
      std::string e;
      { std::lock_guard<std::mutex> g(mu_); e = lastError_; }
      Json j = Json::obj();
      j.set("version", Json::num((double)rt->version));
      j.set("error", e.empty() ? Json::null() : Json::str(e));
      j.set("auth", Json::boolean(authReq));
      Response r; r.body = j.dump(); return r;
    }
    if (p == "/_me") {  // quién soy y qué puedo hacer (para que el panel oculte lo que no está permitido)
      if (rq.method != "GET") return notAllowed("GET");
      Json j = Json::obj(), perm = Json::obj();
      j.set("auth", Json::boolean(authReq));
      j.set("name", authReq ? Json::str(who.name) : Json::null());
      j.set("role", authReq ? Json::str(who.role) : Json::null());
      j.set("super", Json::boolean(who.super));
      j.set("session", Json::boolean(who.session));
      for (auto& m : rt->app.models) {
        Json c = Json::obj(), deny = Json::arr(), ownOnly = Json::arr();
        for (const char* a : {"read", "create", "update", "delete"}) {
          Perm pm = accessLevel(rt->app, who, m, a);
          c.set(a, Json::boolean(pm != Perm::None));
          if (pm == Perm::Own) ownOnly.push(Json::str(a));
        }
        for (auto& fl : m.flows) for (auto& st : fl.order) if (authReq && !canEnter(who, m, st)) deny.push(Json::str(st));
        c.set("denyEnter", std::move(deny));
        c.set("ownerField", m.ownerField.empty() ? Json::null() : Json::str(m.ownerField));
        c.set("ownOnly", std::move(ownOnly));
        perm.set(m.route, std::move(c));
      }
      j.set("can", std::move(perm));
      Response r; r.body = j.dump(); return r;
    }
    if (p == "/api/_audit") {
      if (rq.method != "GET") return notAllowed("GET, OPTIONS");
      if (authReq && !who.super && who.role != "admin")
        return fail(403, "forbidden", "solo el rol 'admin' puede consultar el registro de auditoría");
      long limit = 50, offset = 0;
      auto it = rq.query.find("limit");
      if (it != rq.query.end()) { if (!parseInt(it->second, limit) || limit < 1) return fail(400, "invalid_param", "limit debe ser >= 1"); if (limit > 500) limit = 500; }
      it = rq.query.find("offset");
      if (it != rq.query.end()) { if (!parseInt(it->second, offset)) return fail(400, "invalid_param", "offset debe ser >= 0"); }
      std::string actor, act, res;
      if ((it = rq.query.find("actor")) != rq.query.end()) actor = it->second;
      if ((it = rq.query.find("action")) != rq.query.end()) act = it->second;
      if ((it = rq.query.find("resource")) != rq.query.end()) res = it->second;
      return ok(200, db_->listAudit(limit, offset, actor, act, res));
    }

    if (p.rfind("/api/", 0) == 0) {
      std::string rest = p.substr(5), idPart;
      size_t sl = rest.find('/');
      std::string route = rest.substr(0, sl);
      if (sl != std::string::npos) idPart = rest.substr(sl + 1);
      const Model* m = rt->app.findRoute(route);
      if (!m) return fail(404, "not_found", "no existe el recurso '" + route + "'");
      std::string action = rq.method == "GET" ? "read" : rq.method == "POST" ? "create" : rq.method == "PUT" ? "update" : rq.method == "DELETE" ? "delete" : "";
      if (!action.empty() && !can(rt->app, who, *m, action)) return forbidden(who, *m, action);
      try { return crud(rt->app, *m, rq, idPart, sl != std::string::npos, who); }
      catch (const RuleError& e) {
        Json d = Json::arr();
        addErr(d, e.field, e.what());
        return fail(422, "validation", "datos inválidos", d);
      }
      catch (const DbError& e) {
        if (e.fk) {
          if (rq.method == "DELETE") {
            std::string m = e.what();
            if (m.find("no se puede eliminar") == 0) return fail(409, "in_use", m);
            return fail(409, "in_use", "no se puede eliminar: otros registros dependen de este");
          }
          return fail(422, "invalid_reference", "una referencia apunta a un registro que no existe");
        }
        if (e.constraint) {
          std::string cols = uniqueColumns(e.what());
          size_t n = cols.empty() ? 0 : 1 + std::count(cols.begin(), cols.end(), ',');
          return fail(409, "conflict", cols.empty() ? "ya existe un registro con ese valor (campo unique) o se violó una restricción"
                                                    : n == 1 ? "ya existe un registro con ese valor en: " + cols
                                                             : "ya existe un registro con esa combinación de: " + cols);
        }
        fprintf(stderr, "[db] %s\n", e.what());
        return fail(500, "db_error", "error de base de datos");
      }
    }
    return fail(404, "not_found", "ruta no encontrada");
  }

 private:
  std::string file_, dbOverride_;
  std::unique_ptr<Database> db_;
  std::mutex mu_;
  std::shared_ptr<const Runtime> rt_;
  std::string lastError_;
  std::string token_;
  long long sessionTtl_ = 12 * 3600;  // duración de una sesión de inicio de sesión
  bool studioEnabled_ = false;
  bool trustProxy_ = false;
  bool privateSchema_ = false;

  std::string clientIp(const Request& rq) const {
    if (!trustProxy_) return rq.peer;
    auto trim = [](std::string s) {
      size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
      return a == std::string::npos ? "" : s.substr(a, b - a + 1);
    };
    if (auto it = rq.headers.find("x-forwarded-for"); it != rq.headers.end() && !it->second.empty()) {
      size_t c = it->second.find(',');
      std::string first = trim(c == std::string::npos ? it->second : it->second.substr(0, c));
      if (!first.empty()) return first.substr(0, 64);
    }
    if (auto it = rq.headers.find("x-real-ip"); it != rq.headers.end() && !it->second.empty()) {
      std::string ip = trim(it->second);
      if (!ip.empty()) return ip.substr(0, 64);
    }
    return rq.peer;
  }

  static Json checkJsonObj(const std::string& src, const std::string& file) {
    Json out = Json::obj();
    try {
      App app = parse(src, file);
      out.set("ok", Json::boolean(true));
      out.set("app", Json::str(app.name));
      Json ms = Json::arr();
      for (auto& m : app.models) {
        Json mj = Json::obj();
        mj.set("name", Json::str(m.name));
        mj.set("route", Json::str("/api/" + m.route));
        ms.push(std::move(mj));
      }
      out.set("models", std::move(ms));
      out.set("diagnostics", Json::arr());
    } catch (const ParseError& e) {
      Json d = Json::obj();
      d.set("file", Json::str(file));
      d.set("line", Json::num(e.line));
      d.set("col", Json::num(e.col));
      d.set("message", Json::str(e.msg));
      std::string key = "¿quisiste decir '";
      size_t a = e.msg.find(key);
      if (a != std::string::npos) {
        a += key.size();
        size_t b = e.msg.find('\'', a);
        if (b != std::string::npos) d.set("suggestion", Json::str(e.msg.substr(a, b - a)));
      }
      Json arr = Json::arr();
      arr.push(std::move(d));
      out.set("ok", Json::boolean(false));
      out.set("diagnostics", std::move(arr));
    }
    return out;
  }

  Response handleStudio(const App& app, const Request& rq) {
    // Protección CSRF: los sitios externos no pueden añadir X-DPX-Studio con CORS por defecto.
    auto hdrIt = rq.headers.find("x-dpx-studio");
    if (hdrIt == rq.headers.end() || hdrIt->second != "1")
      return fail(403, "forbidden", "cabecera X-DPX-Studio: 1 requerida");
    const std::string& p = rq.path;
    bool sensitive = (p == "/_studio/source" || p == "/_studio/save" || p == "/_studio/ask");
    if (sensitive && authRequired(app)) {
      Identity who = authenticate(rq);
      if (!who.authed) {
        Response r = fail(401, "unauthorized", "se requiere sesión de administrador para Detoprox Studio");
        r.headers.push_back({"WWW-Authenticate", "Bearer"});
        return r;
      }
      if (!who.super && who.role != "admin")
        return fail(403, "forbidden", "solo el rol 'admin' puede editar el archivo .dpx en Studio");
    }
    if (p == "/_studio/source") {
      if (rq.method != "GET") return notAllowed("GET");
      std::ifstream in(file_, std::ios::binary);
      if (!in) return fail(500, "io_error", "no se pudo leer '" + file_ + "'");
      std::ostringstream ss; ss << in.rdbuf();
      Json j = Json::obj();
      j.set("file", Json::str(file_));
      j.set("source", Json::str(ss.str()));
      Response r = ok(200, j);
      r.headers.push_back({"Cache-Control", "no-store"});
      return r;
    }
    if (p == "/_studio/check") {
      if (rq.method != "POST") return notAllowed("POST");
      Json body;
      if (!readBody(rq, body) || body.kind != Json::Obj) return fail(400, "invalid_json", "envía {\"source\": \"...\"}");
      const Json* s = body.find("source");
      if (!s || s->kind != Json::Str) return fail(400, "invalid_request", "falta 'source'");
      return ok(200, checkJsonObj(s->s, file_));
    }
    if (p == "/_studio/fmt") {
      if (rq.method != "POST") return notAllowed("POST");
      Json body;
      if (!readBody(rq, body) || body.kind != Json::Obj) return fail(400, "invalid_json", "envía {\"source\": \"...\"}");
      const Json* s = body.find("source");
      if (!s || s->kind != Json::Str) return fail(400, "invalid_request", "falta 'source'");
      try {
        App parsed = parse(s->s, file_);
        std::string formatted = formatDpx(parsed, s->s);
        parse(formatted, file_);
        Json j = Json::obj();
        j.set("source", Json::str(formatted));
        return ok(200, j);
      } catch (const ParseError& e) {
        return fail(422, "parse_error", e.what());
      }
    }
    if (p == "/_studio/save") {
      if (rq.method != "POST") return notAllowed("POST");
      Json body;
      if (!readBody(rq, body) || body.kind != Json::Obj) return fail(400, "invalid_json", "envía {\"source\": \"...\"}");
      const Json* s = body.find("source");
      if (!s || s->kind != Json::Str) return fail(400, "invalid_request", "falta 'source'");
      Json chk = checkJsonObj(s->s, file_);
      if (!chk.find("ok")->b) return ok(422, chk);
      std::string tmpPath = file_ + ".dpxtmp";
      {
        std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
        if (!out) return fail(500, "io_error", "no se pudo escribir el archivo temporal");
        out << s->s;
      }
      std::error_code ec;
      std::filesystem::rename(tmpPath, file_, ec);
      if (ec) {
        std::filesystem::remove(tmpPath, ec);
        return fail(500, "io_error", "no se pudo reemplazar '" + file_ + "'");
      }
      std::string err;
      if (!reload(err)) return fail(422, "reload_error", err);
      auto nrt = runtime();
      Json j = Json::obj();
      j.set("ok", Json::boolean(true));
      j.set("version", Json::num((double)(nrt ? nrt->version : 0)));
      return ok(200, j);
    }
    if (p == "/_studio/ask") {
      if (rq.method != "POST") return notAllowed("POST");
      Json body;
      if (!readBody(rq, body) || body.kind != Json::Obj) return fail(400, "invalid_json", "envía {\"prompt\": \"...\", \"source\": \"...\"}");
      const Json* pr = body.find("prompt");
      if (!pr || pr->kind != Json::Str || pr->s.empty()) return fail(400, "invalid_request", "falta 'prompt'");
      std::string curSrc;
      if (const Json* s = body.find("source")) if (s->kind == Json::Str) curSrc = s->s;
      AiResult ar = askAi(AiConfig::fromEnv(), pr->s, curSrc);
      if (!ar.ok) return fail(ar.error.find("DPX_AI_KEY") != std::string::npos ? 503 : 422, "ai_error", ar.error);
      Json j = Json::obj();
      j.set("ok", Json::boolean(true));
      j.set("code", Json::str(ar.code));
      j.set("attempts", Json::num((double)ar.attempts));
      return ok(200, j);
    }
    return fail(404, "not_found", "ruta de Studio no encontrada");
  }

  // Límite de intentos de inicio de sesión (en memoria: se reinicia al reiniciar el servidor).
  struct Attempts { int fails = 0; long long last = 0, lockUntil = 0; };
  std::map<std::string, Attempts> failsUser_, failsIp_;
  std::mutex rlMu_;

  // ---------------- inicio de sesión con usuario y contraseña ----------------
  // Segundos que faltan para poder volver a intentarlo (0 = permitido).
  long long retryAfter(const std::string& user, const std::string& ip) {
    std::lock_guard<std::mutex> g(rlMu_);
    long long now = (long long)std::time(nullptr), w = 0;
    for (auto* m : {&failsUser_, &failsIp_}) {
      const std::string& k = m == &failsUser_ ? user : ip;
      auto it = m->find(k);
      if (it != m->end() && it->second.lockUntil > now) w = std::max(w, it->second.lockUntil - now);
    }
    return w;
  }
  // 5 fallos seguidos de un usuario (o 10 desde una misma IP) bloquean durante 15 s, 30 s, 60 s… hasta 15 minutos.
  void recordFail(const std::string& user, const std::string& ip) {
    std::lock_guard<std::mutex> g(rlMu_);
    long long now = (long long)std::time(nullptr);
    if (failsUser_.size() > 5000) failsUser_.clear();  // tope de memoria ante nombres inventados
    if (failsIp_.size() > 5000) failsIp_.clear();
    auto bump = [&](Attempts& a, int limit, long long base) {
      if (now - a.last > 900) a.fails = 0;  // 15 minutos sin fallos: se olvida
      a.last = now;
      a.fails++;
      if (a.fails >= limit) a.lockUntil = now + std::min<long long>(900, base << std::min(a.fails - limit, 6));
    };
    bump(failsUser_[user], 5, 15);
    bump(failsIp_[ip], 10, 15);
  }
  void recordSuccess(const std::string& user, const std::string& ip) {
    std::lock_guard<std::mutex> g(rlMu_);
    failsUser_.erase(user);
    failsIp_.erase(ip);
  }

  Response login(const Request& rq) {
    if (rq.method != "POST") return notAllowed("POST");
    Json body;
    if (!readBody(rq, body) || body.kind != Json::Obj) return fail(400, "invalid_json", "envía JSON: {\"user\": \"…\", \"password\": \"…\"}");
    const Json* u = body.find("user");
    const Json* p = body.find("password");
    if (!u || !p || u->kind != Json::Str || p->kind != Json::Str || u->s.empty() || u->s.size() > 64 || p->s.size() > 256)
      return fail(400, "invalid_request", "envía {\"user\": \"…\", \"password\": \"…\"}");
    if (!db_) return fail(503, "not_ready", "el servicio aún no está listo");
    std::string ip = clientIp(rq);
    long long wait = retryAfter(u->s, ip);
    if (wait > 0) {
      Response r = fail(429, "too_many_attempts", "Demasiados intentos. Espera " + std::to_string(wait) + " s e inténtalo de nuevo.");
      r.headers.push_back({"Retry-After", std::to_string(wait)});
      return r;
    }
    UserAuth ua;
    bool found = db_->userAuth(u->s, ua);
    // Se calcula PBKDF2 aunque el usuario no exista: así no se puede averiguar qué usuarios existen por el tiempo de respuesta.
    std::string hash = toHex(pbkdf2Sha256(p->s, found ? ua.salt : std::string("0123456789abcdef0123456789abcdef"), found ? ua.iter : DPX_PASS_ITERATIONS, 32));
    if (!found || !constEq(hash, ua.hash)) {
      recordFail(u->s, ip);
      db_->logAudit(u->s, "", ip, "login_failed", "_session", 0, "");
      return fail(401, "unauthorized", "usuario o contraseña incorrectos");
    }
    recordSuccess(u->s, ip);
    std::string token;
    if (!randomHex(32, token)) return fail(500, "internal", "no se pudo generar la sesión");
    long long now = (long long)std::time(nullptr);
    db_->createSession(sha256Hex(token), ua.name, now + sessionTtl_, now);
    db_->logAudit(ua.name, ua.role, ip, "login", "_session", 0, "");
    Json j = Json::obj();
    j.set("token", Json::str(token));
    j.set("expires", Json::num((double)(now + sessionTtl_)));
    j.set("name", Json::str(ua.name));
    j.set("role", Json::str(ua.role));
    Response r; r.body = j.dump();
    r.headers.push_back({"Cache-Control", "no-store"});
    return r;
  }

  Response changePassword(const Request& rq, const Identity& who) {
    if (rq.method != "POST") return notAllowed("POST");
    if (!who.authed) {
      Response r = fail(401, "unauthorized", "se requiere sesión activa");
      r.headers.push_back({"WWW-Authenticate", "Bearer"});
      return r;
    }
    if (who.super) return fail(403, "forbidden", "el token maestro no tiene contraseña propia; usa DPX_TOKEN");
    if (!db_) return fail(503, "not_ready", "el servicio aún no está listo");
    Json body;
    if (!readBody(rq, body) || body.kind != Json::Obj)
      return fail(400, "invalid_json", "envía {\"currentPassword\": \"…\", \"newPassword\": \"…\"}");
    const Json* cp = body.find("currentPassword");
    const Json* np = body.find("newPassword");
    if (!cp || !np || cp->kind != Json::Str || np->kind != Json::Str)
      return fail(400, "invalid_request", "envía {\"currentPassword\": \"…\", \"newPassword\": \"…\"}");
    UserAuth ua;
    bool found = db_->userAuth(who.name, ua);
    std::string curHash = toHex(pbkdf2Sha256(cp->s, found ? ua.salt : std::string("0123456789abcdef0123456789abcdef"), found ? ua.iter : DPX_PASS_ITERATIONS, 32));
    if (!found || !constEq(curHash, ua.hash))
      return fail(401, "unauthorized", "contraseña actual incorrecta");
    if (np->s.size() < 10) return fail(422, "validation", "la nueva contraseña debe tener al menos 10 caracteres");
    if (np->s.size() > 256) return fail(422, "validation", "la nueva contraseña no puede pasar de 256 caracteres");
    if (np->s == who.name) return fail(422, "validation", "la nueva contraseña no puede ser igual al nombre de usuario");
    if (np->s == cp->s) return fail(422, "validation", "la nueva contraseña debe ser distinta de la actual");
    std::string salt;
    if (!randomHex(16, salt)) return fail(500, "internal", "no se pudo generar la sal");
    db_->setUserPassword(who.name, salt, toHex(pbkdf2Sha256(np->s, salt, DPX_PASS_ITERATIONS, 32)), DPX_PASS_ITERATIONS);
    std::string token;
    if (!randomHex(32, token)) return fail(500, "internal", "no se pudo generar la nueva sesión");
    long long now = (long long)std::time(nullptr);
    db_->createSession(sha256Hex(token), ua.name, now + sessionTtl_, now);
    db_->logAudit(ua.name, ua.role, clientIp(rq), "password_change", "_users", 0, "");
    Json j = Json::obj();
    j.set("token", Json::str(token));
    j.set("expires", Json::num((double)(now + sessionTtl_)));
    j.set("name", Json::str(ua.name));
    j.set("role", Json::str(ua.role));
    Response r; r.body = j.dump();
    r.headers.push_back({"Cache-Control", "no-store"});
    return r;
  }

  // "UNIQUE constraint failed: tabla.a, tabla.b" -> "a, b" (nombres que el propio usuario declaró en el .dpx).
  static std::string uniqueColumns(const std::string& msg) {
    const std::string key = "UNIQUE constraint failed: ";
    size_t a = msg.find(key);
    if (a == std::string::npos) return "";
    std::string rest = msg.substr(a + key.size()), out;
    size_t i = 0;
    while (i < rest.size()) {
      size_t e = rest.find(", ", i);
      std::string part = rest.substr(i, e == std::string::npos ? std::string::npos : e - i);
      size_t dot = part.find('.');
      out += (out.empty() ? "" : ", ") + (dot == std::string::npos ? part : part.substr(dot + 1));
      if (e == std::string::npos) break;
      i = e + 2;
    }
    return out;
  }

  // ---------------- autenticación y permisos ----------------
  Identity authenticate(const Request& rq) {
    Identity w;
    auto it = rq.headers.find("authorization");
    if (it == rq.headers.end() || it->second.compare(0, 7, "Bearer ") != 0) return w;
    std::string tok = it->second.substr(7);
    if (!token_.empty() && constEq(tok, token_)) { w.authed = w.super = true; w.name = "token"; w.role = "admin"; return w; }
    if (tok.empty() || tok.size() > 256 || !db_) return w;
    std::string name, role, hash = sha256Hex(tok);
    long long now = (long long)std::time(nullptr);
    if (db_->sessionUser(hash, now, name, role)) { w.authed = w.session = true; w.name = name; w.role = role; return w; }
    if (db_->userByHash(hash, name, role, now)) { w.authed = true; w.name = name; w.role = role; }
    return w;
  }
  // Hay autenticación si existe un token maestro, usuarios, roles o algún bloque `access`: así un archivo que
  // declara permisos nunca queda abierto por olvido (sin usuarios ni token rechaza todo).
  bool authRequired(const App& app) {
    if (!token_.empty() || !app.roles.empty()) return true;
    for (auto& m : app.models) if (m.access.declared) return true;
    return db_ && db_->hasUsers();
  }
  static bool roleIn(const std::vector<RoleRef>& rs, const Identity& w) {
    for (auto& r : rs) if (r.name == "any" || r.name == w.role) return true;
    return false;
  }
  enum class Perm { None, Own, All };
  Perm accessLevel(const App& app, const Identity& w, const Model& m, const std::string& action) {
    if (!authRequired(app)) return Perm::All;
    if (!w.authed) return Perm::None;
    if (w.super || w.role == "admin") return Perm::All;
    if (!m.access.declared) return app.roles.empty() ? Perm::All : Perm::None;  // con roles declarados, un modelo sin `access` es solo para admin
    auto it = m.access.actions.find(action);
    if (it != m.access.actions.end() && roleIn(it->second, w)) return Perm::All;
    if (!m.ownerField.empty()) {
      auto oit = m.access.ownActions.find(action);
      if (oit != m.access.ownActions.end() && roleIn(oit->second, w)) return Perm::Own;
    }
    return Perm::None;
  }
  bool can(const App& app, const Identity& w, const Model& m, const std::string& action) {
    return accessLevel(app, w, m, action) != Perm::None;
  }
  static bool isOwner(const Model& m, const Json& row, const Identity& w) {
    if (m.ownerField.empty()) return false;
    const Json* ov = row.find(m.ownerField);
    return ov && ov->kind == Json::Str && ov->s == w.name;
  }
  bool canEnter(const Identity& w, const Model& m, const std::string& state) {
    if (w.super || w.role == "admin") return true;
    auto it = m.access.enter.find(state);
    return it == m.access.enter.end() || roleIn(it->second, w);
  }
  static std::string roleList(const std::vector<RoleRef>& rs) {
    std::string l;
    for (auto& r : rs) l += (l.empty() ? "" : ", ") + r.name;
    return l;
  }
  static Response forbidden(const Identity& w, const Model& m, const std::string& action) {
    auto it = m.access.actions.find(action);
    auto oit = m.access.ownActions.find(action);
    std::string parts;
    if (it != m.access.actions.end()) parts += roleList(it->second);
    if (oit != m.access.ownActions.end()) parts += (parts.empty() ? "" : ", ") + roleList(oit->second) + " (propios)";
    std::string who = parts.empty() ? "solo admin" : "permitido para: " + parts + ", admin";
    return fail(403, "forbidden", "el rol '" + w.role + "' no tiene permiso de '" + action + "' sobre " + m.route + " (" + who + ")");
  }
  static Response forbiddenEnter(const Identity& w, const Model& m, const std::string& state) {
    return fail(403, "forbidden", "el rol '" + w.role + "' no puede pasar a '" + state + "' (permitido para: " + roleList(m.access.enter.at(state)) + ", admin)");
  }

  // Comparación en tiempo constante (no revela cuántos caracteres coinciden).
  static bool constEq(const std::string& a, const std::string& b) {
    unsigned char d = a.size() != b.size();
    size_t n = std::max(a.size(), b.size());
    for (size_t i = 0; i < n; i++) d |= (unsigned char)((i < a.size() ? a[i] : 0) ^ (i < b.size() ? b[i] : 0));
    return d == 0;
  }

  using Values = Database::Values;

  static Response fail(int status, const std::string& code, const std::string& msg, Json details = Json()) {
    Json e = Json::obj(), w = Json::obj();
    e.set("code", Json::str(code));
    e.set("message", Json::str(msg));
    if (details.kind == Json::Arr) e.set("details", std::move(details));
    w.set("error", std::move(e));
    Response r; r.status = status; r.body = w.dump();
    return r;
  }
  static Response notAllowed(const std::string& allow) {
    Response r = fail(405, "method_not_allowed", "método no permitido");
    r.headers.push_back({"Allow", allow});
    return r;
  }
  static Response ok(int status, const Json& j) { Response r; r.status = status; r.body = j.dump(); return r; }

  static bool parseId(const std::string& s, long long& id) {
    if (s.empty() || s.size() > 18) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    id = std::strtoll(s.c_str(), nullptr, 10);
    return true;
  }
  static bool parseInt(const std::string& s, long& v) {
    if (s.empty() || s.size() > 9) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    v = std::strtol(s.c_str(), nullptr, 10);
    return true;
  }
  static size_t charLen(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++;
    return n;
  }
  static std::string enumList(const Field& f) {
    std::string l;
    for (auto& e : f.enumValues) l += (l.empty() ? "" : ", ") + e;
    return l;
  }
  static Param defaultParam(const Field& f) {
    switch (f.type) {
      case Type::Int: return Param::Int(std::strtoll(f.defval->c_str(), nullptr, 10));
      case Type::Decimal: return Param::Dbl(std::strtod(f.defval->c_str(), nullptr));
      case Type::Bool: return Param::Int(*f.defval == "true" ? 1 : 0);
      case Type::Text: case Type::Date: case Type::DateTime: case Type::Enum: return Param::Txt(*f.defval);
      case Type::Ref: break;
    }
    return Param::Null();
  }

  static void addErr(Json& details, const std::string& field, const std::string& msg, int row = 0) {
    Json d = Json::obj();
    if (row > 0) d.set("row", Json::num(row));
    d.set("field", Json::str(field));
    d.set("message", Json::str(msg));
    details.push(std::move(d));
  }

  // Valida el cuerpo y produce los valores a guardar. `row` > 0 solo en importaciones CSV.
  static bool validate(const Model& m, const Json& body, bool create, Values& out, Json& details, int row = 0) {
    auto err = [&](const std::string& f, const std::string& msg) { addErr(details, f, msg, row); };
    details = Json::arr();
    if (body.kind != Json::Obj) { err("", "el cuerpo debe ser un objeto JSON"); return false; }
    for (auto& kv : body.o) {
      if (kv.first == "id") err("id", "no se puede enviar ni modificar");
      else if (!m.find(kv.first)) err(kv.first, "campo desconocido");
    }
    for (auto& f : m.fields) {
      const Json* v = body.find(f.name);
      if (f.computed) {
        if (v) err(f.name, "es un campo calculado; no se puede enviar");
        continue;
      }
      if (!v) {
        if (create) {
          if (f.defval) out.push_back({&f, defaultParam(f)});
          else if (f.required) err(f.name, "es obligatorio");
        }
        continue;
      }
      if (v->isNull()) {
        if (f.required) err(f.name, "no puede ser nulo");
        else out.push_back({&f, Param::Null()});
        continue;
      }
      switch (f.type) {
        case Type::Text: {
          if (v->kind != Json::Str) { err(f.name, "debe ser texto"); break; }
          size_t n = charLen(v->s);
          if (f.required && n == 0) { err(f.name, "no puede estar vacío"); break; }
          if (f.minlen && (long)n < *f.minlen) { err(f.name, "debe tener al menos " + std::to_string(*f.minlen) + " caracteres"); break; }
          if (f.maxlen && (long)n > *f.maxlen) { err(f.name, "debe tener como máximo " + std::to_string(*f.maxlen) + " caracteres"); break; }
          out.push_back({&f, Param::Txt(v->s)});
          break;
        }
        case Type::Int:
        case Type::Decimal: {
          if (v->kind != Json::Num || !std::isfinite(v->n)) { err(f.name, "debe ser un número"); break; }
          if (f.type == Type::Int && (v->n != std::floor(v->n) || std::fabs(v->n) > 9e15)) { err(f.name, "debe ser un entero"); break; }
          if (f.min && v->n < *f.min) { err(f.name, "debe ser ≥ " + Json::num(*f.min).dump()); break; }
          if (f.max && v->n > *f.max) { err(f.name, "debe ser ≤ " + Json::num(*f.max).dump()); break; }
          out.push_back({&f, f.type == Type::Int ? Param::Int((long long)v->n) : Param::Dbl(v->n)});
          break;
        }
        case Type::Bool:
          if (v->kind != Json::Bool) { err(f.name, "debe ser true o false"); break; }
          out.push_back({&f, Param::Int(v->b ? 1 : 0)});
          break;
        case Type::Date:
          if (v->kind != Json::Str || !validDate(v->s)) { err(f.name, "debe ser una fecha válida AAAA-MM-DD"); break; }
          out.push_back({&f, Param::Txt(v->s)});
          break;
        case Type::DateTime:
          if (v->kind != Json::Str || !validDateTime(v->s)) { err(f.name, "debe ser fecha y hora ISO válida, p.ej. 2026-03-01T14:30"); break; }
          out.push_back({&f, Param::Txt(v->s)});
          break;
        case Type::Enum:
          if (v->kind != Json::Str || std::find(f.enumValues.begin(), f.enumValues.end(), v->s) == f.enumValues.end()) { err(f.name, "debe ser uno de: " + enumList(f)); break; }
          out.push_back({&f, Param::Txt(v->s)});
          break;
        case Type::Ref:
          if (v->kind != Json::Num || v->n != std::floor(v->n) || v->n < 1 || v->n > 9e15) { err(f.name, "debe ser el id (entero ≥ 1) de un " + f.refModel); break; }
          out.push_back({&f, Param::Int((long long)v->n)});
          break;
      }
    }
    return details.a.empty();
  }

  // ---------- expresiones: campos calculados y reglas `check` ----------
  static Val toVal(const Json& j) {
    switch (j.kind) {
      case Json::Num: return Val::num(j.n);
      case Json::Str: return Val::str(j.s);
      case Json::Bool: return Val::boolean(j.b);
      default: return Val::null();
    }
  }
  static Json valToJson(const Field& f, const Val& v) {
    if (v.k == Val::Null) return Json::null();
    switch (f.type) {
      case Type::Int: return v.k == Val::Num ? Json::num(std::round(v.n)) : Json::null();
      case Type::Decimal: return v.k == Val::Num ? Json::num(v.n) : Json::null();
      case Type::Text: return v.k == Val::Str ? Json::str(v.s) : Json::null();
      case Type::Bool: return v.k == Val::Bool ? Json::boolean(v.b) : Json::null();
      default: return Json::null();
    }
  }
  static Json paramToJson(const Field& f, const Param& p) {
    switch (p.k) {
      case Param::N: return Json::null();
      case Param::D: return Json::num(p.d);
      case Param::T: return Json::str(p.t);
      case Param::I: return f.type == Type::Bool ? Json::boolean(p.i != 0) : Json::num((double)p.i);
    }
    return Json::null();
  }

  CallEnv makeCallEnv(const App& app, const Model& m, long long recordId) const {
    return [this, &app, &m, recordId](const std::string& fn, const std::vector<std::string>& args) -> Val {
      if (recordId <= 0 || !db_ || args.empty()) return Val::num(0);
      const Model* cm = app.findModel(args[0]);
      if (!cm) return Val::num(0);
      bool isSum = fn == "child_sum";
      std::string sumCol = isSum && args.size() >= 2 ? args[1] : "";
      size_t refIdx = isSum ? 2 : 1;
      std::string refCol;
      if (args.size() > refIdx) {
        refCol = args[refIdx];
      } else {
        for (auto& cf : cm->fields)
          if (!cf.computed && cf.type == Type::Ref && cf.refModel == m.name) { refCol = cf.name; break; }
      }
      if (refCol.empty()) return Val::num(0);
      return Val::num(db_->childAgg(*cm, refCol, recordId, sumCol));
    };
  }

  // Devuelve el registro con los campos calculados evaluados, en el orden declarado.
  static Json withComputed(const Model& m, const Json& row, const CallEnv& callEnv = nullptr) {
    bool any = false;
    for (auto& f : m.fields) if (f.computed) any = true;
    if (!any) return row;
    std::map<std::string, Val> env;
    for (auto& kv : row.o) env[kv.first] = toVal(kv.second);
    Json out = Json::obj();
    if (const Json* id = row.find("id")) out.set("id", *id);
    for (auto& f : m.fields) {
      if (!f.computed) { const Json* v = row.find(f.name); out.set(f.name, v ? *v : Json::null()); continue; }
      Val v = evalExpr(*f.expr, [&](const std::string& n) { auto it = env.find(n); return it == env.end() ? Val::null() : it->second; }, callEnv);
      Json j = valToJson(f, v);
      env[f.name] = toVal(j);
      out.set(f.name, std::move(j));
    }
    return out;
  }

  Json withComputedRow(const App& app, const Model& m, const Json& row) const {
    const Json* idJ = row.find("id");
    long long id = (idJ && idJ->kind == Json::Num) ? (long long)idJ->n : 0;
    return withComputed(m, row, makeCallEnv(app, m, id));
  }

  // Registro resultante de aplicar `vals` sobre `base` (o sobre vacío al crear), solo campos guardados.
  static Json recordFromValues(const Model& m, const Json* base, const Values& vals) {
    Json rec = Json::obj();
    if (base) if (const Json* id = base->find("id")) rec.set("id", *id);
    for (auto& f : m.fields) {
      if (f.computed) continue;
      const Json* old = base ? base->find(f.name) : nullptr;
      rec.set(f.name, old ? *old : Json::null());
    }
    for (auto& v : vals) rec.set(v.first->name, paramToJson(*v.first, v.second));
    return rec;
  }

  // Evalúa las reglas `check`. Un resultado vacío (campo sin valor) no falla, como en SQL.
  static bool runChecks(const Model& m, const Json& full, Json& details, int row = 0, const CallEnv& callEnv = nullptr) {
    if (m.checks.empty()) return true;
    std::map<std::string, Val> env;
    for (auto& kv : full.o) env[kv.first] = toVal(kv.second);
    Env lookup = [&](const std::string& n) { auto it = env.find(n); return it == env.end() ? Val::null() : it->second; };
    for (auto& c : m.checks) {
      Val v = evalExpr(*c.expr, lookup, callEnv);
      if (v.k == Val::Bool && !v.b) addErr(details, c.field, c.message.empty() ? "no cumple la regla: " + c.src : c.message, row);
    }
    return details.a.empty();
  }

  static Json valToRaw(const Val& v) {
    switch (v.k) {
      case Val::Num: return Json::num(v.n);
      case Val::Str: return Json::str(v.s);
      case Val::Bool: return Json::boolean(v.b);
      default: return Json::null();
    }
  }

  // Flujos de estado: al crear exige el estado inicial; al actualizar solo admite las transiciones
  // declaradas. Al entrar en un estado aplica sus acciones `on <estado> set campo = expr` y luego
  // comprueba sus condiciones `on [desde ->] <estado> require cond`.
  static bool applyFlows(const Model& m, const Json* base, Values& vals, Json& details, int row = 0, std::vector<std::string>* entered = nullptr, const CallEnv& callEnv = nullptr) {
    for (auto& fl : m.flows) {
      const Field* f = m.find(fl.field);
      const Param* np = nullptr;
      for (auto& v : vals) if (v.first == f) np = &v.second;
      std::string entering, fromState;
      if (!base) {
        if (!np || np->k == Param::N) { addErr(details, f->name, "el estado no puede quedar vacío; al crear debe ser '" + fl.initial + "'", row); continue; }
        if (np->t != fl.initial) { addErr(details, f->name, "al crear, el estado inicial debe ser '" + fl.initial + "' (no '" + np->t + "')", row); continue; }
        entering = fl.initial;
      } else if (np) {
        if (np->k == Param::N) { addErr(details, f->name, "el estado no puede quedar vacío", row); continue; }
        const Json* old = base->find(f->name);
        if (!old || old->kind != Json::Str) entering = np->t;  // sin estado previo: se acepta cualquiera
        else if (old->s != np->t) {
          fromState = old->s;
          const std::vector<std::string>* nx = fl.from(old->s);
          if (nx && std::find(nx->begin(), nx->end(), np->t) != nx->end()) entering = np->t;
          else {
            std::string opts;
            if (nx) for (auto& o : *nx) opts += (opts.empty() ? "" : ", ") + o;
            addErr(details, f->name, "no se puede pasar de '" + old->s + "' a '" + np->t + "'. " +
                       (opts.empty() ? "'" + old->s + "' es un estado final." : "Desde '" + old->s + "' se puede ir a: " + opts + "."), row);
            continue;
          }
        }
      }
      if (entering.empty()) continue;
      if (entered) entered->push_back(entering);
      for (auto& a : fl.actions) {
        if (a.state != entering) continue;
        Json rec = withComputed(m, recordFromValues(m, base, vals), callEnv);
        std::map<std::string, Val> env;
        for (auto& kv : rec.o) env[kv.first] = toVal(kv.second);
        Val v = evalExpr(*a.expr, [&](const std::string& n) { auto it = env.find(n); return it == env.end() ? Val::null() : it->second; }, callEnv);
        Json patch = Json::obj();
        patch.set(a.target, valToRaw(v));
        Values pv;
        Json pd;
        if (!validate(m, patch, false, pv, pd)) {
          std::string why = pd.a.empty() ? "valor inválido" : pd.a[0].find("message")->s;
          addErr(details, a.target, "la acción 'on " + a.state + " set " + a.target + "' produjo un valor inválido: " + why, row);
          continue;
        }
        for (auto& p : pv) {
          bool done = false;
          for (auto& cur : vals) if (cur.first == p.first) { cur.second = p.second; done = true; }
          if (!done) vals.push_back(p);
        }
      }
      if (!fl.guards.empty()) {
        Json rec = withComputed(m, recordFromValues(m, base, vals), callEnv);
        std::map<std::string, Val> env;
        for (auto& kv : rec.o) env[kv.first] = toVal(kv.second);
        Env lookup = [&](const std::string& n) { auto it = env.find(n); return it == env.end() ? Val::null() : it->second; };
        for (auto& g : fl.guards) {
          if (g.state != entering) continue;
          if (!g.from.empty() && g.from != fromState) continue;
          Val v = evalExpr(*g.expr, lookup, callEnv);
          if (!(v.k == Val::Bool && v.b)) {
            addErr(details, f->name, g.message.empty() ? ("no se cumple la condición para pasar a '" + entering + "': " + g.src) : g.message, row);
          }
        }
      }
    }
    return details.a.empty();
  }

  // Comprueba que cada referencia apunte a un registro que existe (error por campo).
  bool checkRefs(const App& app, const Values& vals, Json& details, int row = 0) {
    for (auto& v : vals) {
      if (v.first->type != Type::Ref || v.second.k != Param::I) continue;
      const Model* t = app.findModel(v.first->refModel);
      if (t && !db_->exists(*t, v.second.i))
        addErr(details, v.first->name, "no existe " + t->name + " con id " + std::to_string(v.second.i), row);
    }
    return details.a.empty();
  }

  static bool enforceCreateOwner(const Model& m, Json& body, const Identity& who, Response& err) {
    if (m.ownerField.empty() || !who.authed || body.kind != Json::Obj) return true;
    const Json* ov = body.find(m.ownerField);
    if (!who.super && who.role != "admin") {
      if (ov && !ov->isNull()) {
        if (ov->kind != Json::Str || (!ov->s.empty() && ov->s != who.name)) {
          err = fail(403, "forbidden", "no puedes asignar registros a otro usuario");
          return false;
        }
      }
      body.set(m.ownerField, Json::str(who.name));
    } else if (!ov || ov->isNull() || (ov->kind == Json::Str && ov->s.empty())) {
      body.set(m.ownerField, Json::str(who.name));
    }
    return true;
  }

  Response crud(const App& app, const Model& m, const Request& rq, const std::string& idPart, bool hasId, const Identity& who) {
    if (!hasId || idPart.empty()) {
      if (hasId) return fail(404, "not_found", "ruta no encontrada");
      if (rq.method == "GET") {
        std::vector<ListQuery::Filter> extra;
        if (accessLevel(app, who, m, "read") == Perm::Own) extra.push_back({m.ownerField, "=", Param::Txt(who.name)});
        return list(app, m, rq, extra);
      }
      if (rq.method == "POST") return create(app, m, rq, who);
      return notAllowed("GET, POST, OPTIONS");
    }
    if (idPart == "summary") {
      if (rq.method != "GET") return notAllowed("GET, OPTIONS");
      std::vector<ListQuery::Filter> extra;
      if (accessLevel(app, who, m, "read") == Perm::Own) extra.push_back({m.ownerField, "=", Param::Txt(who.name)});
      return summary(app, m, rq, extra);
    }
    if (idPart == "import") {
      if (rq.method != "POST") return notAllowed("POST, OPTIONS");
      return importCsv(app, m, rq, who);
    }
    size_t nested = idPart.find('/');
    if (nested != std::string::npos) {
      if (rq.method != "GET") return notAllowed("GET, OPTIONS");
      std::string pidStr = idPart.substr(0, nested);
      std::string childRoute = idPart.substr(nested + 1);
      if (childRoute.empty() || childRoute.find('/') != std::string::npos) return fail(404, "not_found", "ruta no encontrada");
      long long pid = 0;
      if (!parseId(pidStr, pid)) return fail(400, "invalid_id", "el id debe ser un entero positivo");
      const Model* cm = app.findRoute(childRoute);
      if (!cm) return fail(404, "not_found", "no existe el recurso '" + childRoute + "'");
      Perm cPerm = accessLevel(app, who, *cm, "read");
      if (cPerm == Perm::None) return forbidden(who, *cm, "read");
      Json parentRow;
      if (!db_->get(m, pid, parentRow)) return fail(404, "not_found", m.name + " " + pidStr + " no existe");
      if (accessLevel(app, who, m, "read") == Perm::Own && !isOwner(m, parentRow, who))
        return fail(403, "forbidden", "solo puedes consultar tus propios registros de " + m.route);
      std::vector<const Field*> refs;
      for (auto& cf : cm->fields)
        if (!cf.computed && cf.type == Type::Ref && cf.refModel == m.name) refs.push_back(&cf);
      if (refs.empty()) return fail(404, "not_found", cm->name + " no tiene ninguna relación con " + m.name);
      const Field* viaField = nullptr;
      auto viaIt = rq.query.find("via");
      if (viaIt != rq.query.end() && !viaIt->second.empty()) {
        for (auto* rf : refs) if (rf->name == viaIt->second) viaField = rf;
        if (!viaField) return fail(400, "invalid_param", "el campo '" + viaIt->second + "' no relaciona " + cm->name + " con " + m.name);
      } else if (refs.size() > 1) {
        std::string opts;
        for (auto* rf : refs) opts += (opts.empty() ? "" : ", ") + rf->name;
        return fail(400, "invalid_param", cm->name + " tiene varias relaciones con " + m.name + "; indica ?via=<campo> (" + opts + ")");
      } else {
        viaField = refs[0];
      }
      Request rq2 = rq;
      rq2.query.erase("via");
      std::vector<ListQuery::Filter> extra = {{viaField->name, "=", Param::Int(pid)}};
      if (cPerm == Perm::Own) extra.push_back({cm->ownerField, "=", Param::Txt(who.name)});
      return list(app, *cm, rq2, extra);
    }
    long long id;
    if (!parseId(idPart, id)) return fail(400, "invalid_id", "el id debe ser un entero positivo");
    std::string actor = who.authed ? who.name : "anon", role = who.authed ? who.role : "";
    if (rq.method == "GET") {
      Json row;
      if (!db_->get(m, id, row)) return fail(404, "not_found", m.name + " " + idPart + " no existe");
      if (accessLevel(app, who, m, "read") == Perm::Own && !isOwner(m, row, who))
        return fail(403, "forbidden", "solo puedes ver tus propios registros de " + m.route);
      return ok(200, withComputedRow(app, m, row));
    }
    if (rq.method == "PUT") {
      Json body;
      if (!readBody(rq, body)) return fail(400, "invalid_json", lastJsonErr());
      Json existing;
      if (!db_->get(m, id, existing)) return fail(404, "not_found", m.name + " " + idPart + " no existe");
      if (accessLevel(app, who, m, "update") == Perm::Own && !isOwner(m, existing, who))
        return fail(403, "forbidden", "solo puedes editar tus propios registros de " + m.route);
      if (!m.ownerField.empty() && authRequired(app) && !who.super && who.role != "admin" && body.kind == Json::Obj) {
        if (const Json* ov = body.find(m.ownerField)) {
          const Json* cur = existing.find(m.ownerField);
          bool same = cur && ((ov->isNull() && cur->isNull()) || (ov->kind == Json::Str && cur->kind == Json::Str && ov->s == cur->s));
          if (!same) return fail(403, "forbidden", "solo 'admin' puede cambiar el propietario del registro");
        }
      }
      Values vals;
      Json details;
      if (!validate(m, body, false, vals, details) || !checkRefs(app, vals, details)) return fail(422, "validation", "datos inválidos", details);
      Json chk = Json::arr();
      std::vector<std::string> entered;
      CallEnv callEnv = makeCallEnv(app, m, id);
      if (!applyFlows(m, &existing, vals, chk, 0, &entered, callEnv)) return fail(422, "validation", "datos inválidos", chk);
      for (auto& st : entered) if (!canEnter(who, m, st)) return forbiddenEnter(who, m, st);
      if (!runChecks(m, withComputed(m, recordFromValues(m, &existing, vals), callEnv), chk, 0, callEnv)) return fail(422, "validation", "datos inválidos", chk);
      if (!db_->update(m, id, vals)) return fail(404, "not_found", m.name + " " + idPart + " no existe");
      db_->logAudit(actor, role, clientIp(rq), entered.empty() ? "update" : "transition", m.route, id, entered.empty() ? "" : ("-> " + entered[0]));
      Json row;
      db_->get(m, id, row);
      return ok(200, withComputedRow(app, m, row));
    }
    if (rq.method == "DELETE") {
      if (accessLevel(app, who, m, "delete") == Perm::Own) {
        Json existing;
        if (!db_->get(m, id, existing)) return fail(404, "not_found", m.name + " " + idPart + " no existe");
        if (!isOwner(m, existing, who))
          return fail(403, "forbidden", "solo puedes borrar tus propios registros de " + m.route);
      }
      if (!db_->remove(app, m, id)) return fail(404, "not_found", m.name + " " + idPart + " no existe");
      db_->logAudit(actor, role, clientIp(rq), "delete", m.route, id, "");
      Response r; r.status = 204; return r;
    }
    return notAllowed("GET, PUT, DELETE, OPTIONS");
  }

  static std::string& lastJsonErr() { static thread_local std::string e; return e; }
  static bool readBody(const Request& rq, Json& out) {
    try { out = Json::parse(rq.body); return true; }
    catch (const std::exception& e) { lastJsonErr() = e.what(); return false; }
  }

  Response create(const App& app, const Model& m, const Request& rq, const Identity& who) {
    Json body;
    if (!readBody(rq, body)) return fail(400, "invalid_json", lastJsonErr());
    { Response err; if (!enforceCreateOwner(m, body, who, err)) return err; }
    Values vals;
    Json details;
    if (!validate(m, body, true, vals, details) || !checkRefs(app, vals, details)) return fail(422, "validation", "datos inválidos", details);
    Json chk = Json::arr();
    CallEnv callEnv = makeCallEnv(app, m, 0);
    if (!applyFlows(m, nullptr, vals, chk, 0, nullptr, callEnv)) return fail(422, "validation", "datos inválidos", chk);
    if (!runChecks(m, withComputed(m, recordFromValues(m, nullptr, vals), callEnv), chk, 0, callEnv)) return fail(422, "validation", "datos inválidos", chk);
    long long id = db_->insert(m, vals);
    db_->logAudit(who.authed ? who.name : "anon", who.authed ? who.role : "", clientIp(rq), "create", m.route, id, "");
    Json row;
    db_->get(m, id, row);
    Response r = ok(201, withComputedRow(app, m, row));
    r.headers.push_back({"Location", "/api/" + m.route + "/" + std::to_string(id)});
    return r;
  }

  // ---------- CSV ----------
  static std::string csvCell(const std::string& s, bool guardFormula) {
    std::string v = s;
    // Neutraliza fórmulas de hojas de cálculo (CSV injection): =, +, -, @, tab, retorno.
    if (guardFormula && !v.empty() && (v[0] == '=' || v[0] == '+' || v[0] == '-' || v[0] == '@' || v[0] == '\t' || v[0] == '\r')) v = "'" + v;
    if (v.find_first_of(",\"\r\n") == std::string::npos) return v;
    std::string o = "\"";
    for (char c : v) { if (c == '"') o += '"'; o += c; }
    return o + "\"";
  }

  static Response toCsv(const Model& m, const Json& page) {
    std::string out = "\xEF\xBB\xBF";  // BOM: Excel abre bien los acentos
    out += "id";
    for (auto& f : m.fields) out += "," + csvCell(f.name, false);
    out += "\r\n";
    for (auto& row : page.find("data")->a) {
      out += std::to_string((long long)row.find("id")->n);
      for (auto& f : m.fields) {
        const Json* v = row.find(f.name);
        out += ",";
        if (!v || v->isNull()) continue;
        if (v->kind == Json::Bool) out += v->b ? "true" : "false";
        else if (v->kind == Json::Num) out += v->dump();
        else out += csvCell(v->s, f.type == Type::Text || f.type == Type::Enum);
      }
      out += "\r\n";
    }
    Response r;
    r.ctype = "text/csv; charset=utf-8";
    r.body = out;
    r.headers.push_back({"Content-Disposition", "attachment; filename=\"" + m.route + ".csv\""});
    return r;
  }

  // CSV RFC 4180: comillas, comillas dobles escapadas, saltos de línea dentro de campos.
  static bool parseCsv(std::string s, std::vector<std::vector<std::string>>& rows, std::string& err) {
    if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) s.erase(0, 3);
    std::vector<std::string> row;
    std::string cell;
    bool inQ = false, any = false;
    auto endRow = [&]() {
      row.push_back(cell); cell.clear();
      bool blank = row.size() == 1 && row[0].empty();
      if (!blank) rows.push_back(row);
      row.clear(); any = false;
    };
    for (size_t i = 0; i < s.size(); i++) {
      char c = s[i];
      if (inQ) {
        if (c == '"') { if (i + 1 < s.size() && s[i + 1] == '"') { cell += '"'; i++; } else inQ = false; }
        else cell += c;
      } else if (c == '"' && cell.empty()) { inQ = true; any = true; }
      else if (c == ',') { row.push_back(cell); cell.clear(); any = true; }
      else if (c == '\r') { if (i + 1 < s.size() && s[i + 1] == '\n') i++; endRow(); }
      else if (c == '\n') endRow();
      else cell += c;
    }
    if (inQ) { err = "comillas sin cerrar"; return false; }
    if (any || !cell.empty() || !row.empty()) endRow();
    return true;
  }

  static bool cellToJson(const Field& f, const std::string& s, Json& out, std::string& err) {
    switch (f.type) {
      case Type::Int: case Type::Ref: {
        char* e = nullptr;
        errno = 0;
        long long v = std::strtoll(s.c_str(), &e, 10);
        if (*e || errno) { err = "debe ser un entero"; return false; }
        out = Json::num((double)v); return true;
      }
      case Type::Decimal: {
        char* e = nullptr;
        double v = std::strtod(s.c_str(), &e);
        if (*e || !std::isfinite(v)) { err = "debe ser un número"; return false; }
        out = Json::num(v); return true;
      }
      case Type::Bool: {
        std::string l = s;
        for (auto& c : l) c = (char)std::tolower((unsigned char)c);
        if (l == "true" || l == "1") { out = Json::boolean(true); return true; }
        if (l == "false" || l == "0") { out = Json::boolean(false); return true; }
        err = "debe ser true o false"; return false;
      }
      default: out = Json::str(s); return true;
    }
  }

  Response importCsv(const App& app, const Model& m, const Request& rq, const Identity& who) {
    if (rq.body.empty()) return fail(400, "invalid_csv", "el cuerpo está vacío; envía el CSV con encabezado");
    std::vector<std::vector<std::string>> rows;
    std::string perr;
    if (!parseCsv(rq.body, rows, perr)) return fail(400, "invalid_csv", "CSV inválido: " + perr);
    if (rows.empty()) return fail(400, "invalid_csv", "el CSV no tiene encabezado");
    if (rows.size() - 1 > 5000) return fail(422, "import_failed", "demasiadas filas (máximo 5000 por importación)");
    Json details = Json::arr();
    std::vector<const Field*> cols;  // nullptr = columna ignorada (id)
    std::vector<std::string> seen;
    for (auto& h : rows[0]) {
      std::string name = h;
      size_t a = name.find_first_not_of(" \t"), b = name.find_last_not_of(" \t");
      name = a == std::string::npos ? "" : name.substr(a, b - a + 1);
      if (std::find(seen.begin(), seen.end(), name) != seen.end()) addErr(details, name, "columna repetida en el encabezado", 1);
      seen.push_back(name);
      if (name == "id") cols.push_back(nullptr);
      else if (const Field* f = m.find(name)) cols.push_back(f->computed ? nullptr : f);  // calculados: se ignoran
      else { addErr(details, name, "columna desconocida", 1); cols.push_back(nullptr); }
    }
    if (details.a.empty()) {
      std::vector<Values> all;
      for (size_t r = 1; r < rows.size() && details.a.size() < 50; r++) {
        int rowNo = (int)r + 1;
        if (rows[r].size() != cols.size()) { addErr(details, "", "tiene " + std::to_string(rows[r].size()) + " columnas y el encabezado " + std::to_string(cols.size()), rowNo); continue; }
        Json obj = Json::obj();
        bool bad = false;
        for (size_t c = 0; c < cols.size(); c++) {
          if (!cols[c] || rows[r][c].empty()) continue;
          Json v; std::string e;
          if (!cellToJson(*cols[c], rows[r][c], v, e)) { addErr(details, cols[c]->name, e, rowNo); bad = true; continue; }
          obj.set(cols[c]->name, std::move(v));
        }
        if (bad) continue;
        { Response oerr; if (!enforceCreateOwner(m, obj, who, oerr)) return oerr; }
        Values vals; Json rd;
        if (!validate(m, obj, true, vals, rd, rowNo)) { for (auto& d : rd.a) details.push(d); continue; }
        Json cd = Json::arr();
        CallEnv callEnv = makeCallEnv(app, m, 0);
        if (!checkRefs(app, vals, cd, rowNo)) { for (auto& d : cd.a) details.push(d); continue; }
        if (!applyFlows(m, nullptr, vals, cd, rowNo, nullptr, callEnv)) { for (auto& d : cd.a) details.push(d); continue; }
        if (!runChecks(m, withComputed(m, recordFromValues(m, nullptr, vals), callEnv), cd, rowNo, callEnv)) { for (auto& d : cd.a) details.push(d); continue; }
        all.push_back(std::move(vals));
      }
      if (details.a.empty()) {
        try { db_->insertMany(m, all); }
        catch (const RuleError& e) {
          Json d = Json::arr();
          addErr(d, e.field, e.what(), e.index >= 0 ? e.index + 2 : 0);
          return fail(422, "import_failed", "el archivo tiene errores; no se importó nada", d);
        }
        db_->logAudit(who.authed ? who.name : "anon", who.authed ? who.role : "", clientIp(rq), "import", m.route, 0, std::to_string(all.size()) + " registros");
        Json j = Json::obj();
        j.set("inserted", Json::num((double)all.size()));
        return ok(201, j);
      }
    }
    return fail(422, "import_failed", "el archivo tiene errores; no se importó nada", details);
  }

  // ---------- listado ----------
  static bool toParam(const Field& f, const std::string& s, Param& out, std::string& err) {
    switch (f.type) {
      case Type::Text: case Type::Enum: out = Param::Txt(s); return true;
      case Type::Date:
        if (!validDate(s)) { err = "debe ser una fecha AAAA-MM-DD"; return false; }
        out = Param::Txt(s); return true;
      case Type::DateTime:
        if (s.empty()) { err = "no puede estar vacío"; return false; }
        out = Param::Txt(s); return true;
      case Type::Int: case Type::Ref: {
        char* e = nullptr;
        long long v = std::strtoll(s.c_str(), &e, 10);
        if (s.empty() || *e) { err = "debe ser un entero"; return false; }
        out = Param::Int(v); return true;
      }
      case Type::Decimal: {
        char* e = nullptr;
        double v = std::strtod(s.c_str(), &e);
        if (s.empty() || *e) { err = "debe ser un número"; return false; }
        out = Param::Dbl(v); return true;
      }
      case Type::Bool:
        if (s == "true" || s == "1") { out = Param::Int(1); return true; }
        if (s == "false" || s == "0") { out = Param::Int(0); return true; }
        err = "debe ser true o false"; return false;
    }
    return false;
  }

  struct ComputedFilter { const Field* field; std::string op; Param val; };

  // Filtros por campo (igualdad y rangos), comunes al listado y a los resúmenes. false = `err` trae el 400.
  bool parseFilters(const Model& m, const Request& rq, ListQuery& lq, std::vector<ComputedFilter>& cfs, Response& err) {
    for (auto& f : m.fields) {
      struct V { std::string suffix, op; };
      std::vector<V> variants = {{"", "="}};
      if (f.type == Type::Int || f.type == Type::Decimal || f.type == Type::Date || f.type == Type::DateTime) {
        variants.push_back({"_gte", ">="});
        variants.push_back({"_lte", "<="});
      }
      for (auto& v : variants) {
        auto q = rq.query.find(f.name + v.suffix);
        if (q == rq.query.end()) continue;
        Param p; std::string e;
        if (!toParam(f, q->second, p, e)) { err = fail(400, "invalid_param", "el filtro '" + f.name + v.suffix + "' " + e); return false; }
        if (f.computed) cfs.push_back({&f, v.op, p});
        else lq.filters.push_back({f.name, v.op, p});
      }
    }
    return true;
  }

  static bool matchesComputed(const Json& fullRow, const std::vector<ComputedFilter>& cfs) {
    for (auto& cf : cfs) {
      const Json* jv = fullRow.find(cf.field->name);
      if (!jv || jv->isNull()) return false;
      switch (cf.field->type) {
        case Type::Int:
        case Type::Decimal: {
          if (jv->kind != Json::Num) return false;
          double lhs = jv->n;
          double rhs = cf.val.k == Param::I ? (double)cf.val.i : cf.val.d;
          if (cf.op == "=" && std::fabs(lhs - rhs) > 1e-9) return false;
          if (cf.op == ">=" && lhs < rhs - 1e-12) return false;
          if (cf.op == "<=" && lhs > rhs + 1e-12) return false;
          break;
        }
        case Type::Bool:
          if (jv->kind != Json::Bool || jv->b != (cf.val.i != 0)) return false;
          break;
        default:
          if (jv->kind != Json::Str || jv->s != cf.val.t) return false;
          break;
      }
    }
    return true;
  }

  static int jsonValCmp(const Json* a, const Json* b) {
    auto rank = [](const Json* v) {
      if (!v || v->isNull()) return 0;
      if (v->kind == Json::Num) return 1;
      if (v->kind == Json::Bool) return 2;
      return 3;
    };
    int ra = rank(a), rb = rank(b);
    if (ra != rb) return ra < rb ? -1 : 1;
    if (ra == 0) return 0;
    if (ra == 1) return a->n < b->n ? -1 : a->n > b->n ? 1 : 0;
    if (ra == 2) return (int)a->b < (int)b->b ? -1 : (int)a->b > (int)b->b ? 1 : 0;
    return a->s < b->s ? -1 : a->s > b->s ? 1 : 0;
  }

  static bool lessRow(const Json& a, const Json& b, const std::string& col, bool desc) {
    int c = jsonValCmp(a.find(col), b.find(col));
    if (c != 0) return desc ? (c > 0) : (c < 0);
    const Json* ida = a.find("id");
    const Json* idb = b.find("id");
    return (ida ? ida->n : 0) < (idb ? idb->n : 0);
  }

  // GET /api/<ruta>/summary?group=campo[:day|month|year]&sum=a,b&avg=c&min=d&max=e&order=-count&limit=50 + los filtros del listado.
  Response summary(const App& app, const Model& m, const Request& rq, const std::vector<ListQuery::Filter>& extraFilters = {}) {
    SummaryQuery sq;
    std::vector<ComputedFilter> cfs;
    for (auto& ef : extraFilters) sq.base.filters.push_back(ef);
    auto it = rq.query.find("search");
    if (it != rq.query.end()) sq.base.search = it->second.substr(0, 200);
    { Response e; if (!parseFilters(m, rq, sq.base, cfs, e)) return e; }
    bool needComputed = !cfs.empty();
    const Field* gf = nullptr;
    it = rq.query.find("group");
    if (it != rq.query.end() && !it->second.empty()) {
      std::string g = it->second, by;
      size_t c = g.find(':');
      if (c != std::string::npos) { by = g.substr(c + 1); g = g.substr(0, c); }
      gf = m.find(g);
      if (!gf) return fail(400, "invalid_param", "no se puede agrupar por '" + g + "': ese campo no existe");
      if (!by.empty()) {
        if (gf->type != Type::Date && gf->type != Type::DateTime) return fail(400, "invalid_param", "solo se puede agrupar por día, mes o año un campo date o datetime ('" + g + "' es " + typeName(gf->type) + ")");
        if (by != "day" && by != "month" && by != "year") return fail(400, "invalid_param", "la agrupación debe ser day, month o year");
      }
      if (gf->computed) needComputed = true;
      sq.groupField = g;
      sq.groupBy = by;
    }
    for (const char* fn : {"sum", "avg", "min", "max"}) {
      auto m2 = rq.query.find(fn);
      if (m2 == rq.query.end() || m2->second.empty()) continue;
      size_t i = 0;
      const std::string& lst = m2->second;
      while (i <= lst.size()) {
        size_t e = lst.find(',', i);
        if (e == std::string::npos) e = lst.size();
        std::string n = lst.substr(i, e - i);
        i = e + 1;
        if (n.empty()) continue;
        const Field* f = m.find(n);
        if (!f) return fail(400, "invalid_param", std::string(fn) + ": el campo '" + n + "' no existe");
        bool numeric = f->type == Type::Int || f->type == Type::Decimal;
        bool ordered = numeric || f->type == Type::Date || f->type == Type::DateTime;
        bool minmax = std::string(fn) == "min" || std::string(fn) == "max";
        if (!(minmax ? ordered : numeric))
          return fail(400, "invalid_param", std::string(fn) + " necesita un campo " + (minmax ? "numérico o de fecha" : "numérico (int o decimal)") + ", pero '" + n + "' es " + typeName(f->type));
        if (f->computed) needComputed = true;
        sq.metrics.push_back({fn, n});
        if (sq.metrics.size() > 10) return fail(400, "invalid_param", "como máximo 10 métricas por resumen");
      }
    }
    it = rq.query.find("order");
    if (it != rq.query.end() && !it->second.empty()) {
      std::string o = it->second;
      if (o[0] == '-') { sq.desc = true; o = o.substr(1); }
      bool known = o == "group" || o == "count";
      for (auto& mt : sq.metrics) if (o == mt.first + "_" + mt.second) known = true;
      if (!known) return fail(400, "invalid_param", "no se puede ordenar por '" + o + "': usa group, count o una de las métricas pedidas (p. ej. sum_total)");
      sq.orderKey = o;
    }
    it = rq.query.find("limit");
    if (it != rq.query.end()) {
      if (!parseInt(it->second, sq.limit) || sq.limit < 1) return fail(400, "invalid_param", "limit debe ser un entero ≥ 1");
      if (sq.limit > 1000) sq.limit = 1000;
    }
    if (!needComputed) return ok(200, db_->summary(m, sq));

    struct GroupKey {
      int rank = 0;  // 0=null, 1=num, 2=bool, 3=str
      double n = 0;
      bool b = false;
      std::string s;
      bool operator<(const GroupKey& o) const {
        if (rank != o.rank) return rank < o.rank;
        if (rank == 1) return n < o.n;
        if (rank == 2) return (int)b < (int)o.b;
        if (rank == 3) return s < o.s;
        return false;
      }
    };
    auto toGroupKey = [&](const Json* v) -> GroupKey {
      if (!v || v->isNull()) return {0, 0, false, ""};
      if (!sq.groupBy.empty() && v->kind == Json::Str) {
        size_t len = sq.groupBy == "day" ? 10 : sq.groupBy == "month" ? 7 : 4;
        return {3, 0, false, v->s.substr(0, len)};
      }
      if (v->kind == Json::Num) return {1, v->n, false, ""};
      if (v->kind == Json::Bool) return {2, 0, v->b, ""};
      return {3, 0, false, v->s};
    };
    auto groupKeyToJson = [](const GroupKey& k) -> Json {
      if (k.rank == 0) return Json::null();
      if (k.rank == 1) return Json::num(k.n);
      if (k.rank == 2) return Json::boolean(k.b);
      return Json::str(k.s);
    };
    struct MetricAcc {
      long long cnt = 0;
      double sum = 0, minN = 0, maxN = 0;
      std::string minS, maxS;
      bool isStr = false;
      void add(const Json* v) {
        if (!v || v->isNull()) return;
        if (v->kind == Json::Num) {
          if (cnt == 0) { minN = maxN = v->n; }
          else { if (v->n < minN) minN = v->n; if (v->n > maxN) maxN = v->n; }
          sum += v->n;
          cnt++;
        } else if (v->kind == Json::Str) {
          isStr = true;
          if (cnt == 0) { minS = maxS = v->s; }
          else { if (v->s < minS) minS = v->s; if (v->s > maxS) maxS = v->s; }
          cnt++;
        }
      }
      Json value(const std::string& fn) const {
        if (cnt == 0) return Json::null();
        if (fn == "sum") return Json::num(sum);
        if (fn == "avg") return Json::num(sum / (double)cnt);
        if (fn == "min") return isStr ? Json::str(minS) : Json::num(minN);
        return isStr ? Json::str(maxS) : Json::num(maxN);
      }
    };
    struct Bucket {
      long long count = 0;
      std::vector<MetricAcc> acc;
    };

    std::vector<std::string> metricKeys;
    for (auto& mt : sq.metrics) metricKeys.push_back(mt.first + "_" + mt.second);

    std::map<GroupKey, Bucket> groups;
    Bucket tot;
    tot.acc.resize(sq.metrics.size());

    auto stored = db_->scanRows(m, sq.base);
    for (auto& r : stored) {
      Json full = withComputedRow(app, m, r);
      if (!matchesComputed(full, cfs)) continue;
      tot.count++;
      for (size_t i = 0; i < sq.metrics.size(); i++) tot.acc[i].add(full.find(sq.metrics[i].second));
      if (gf) {
        GroupKey gk = toGroupKey(full.find(gf->name));
        auto& bk = groups[gk];
        if (bk.acc.empty() && !sq.metrics.empty()) bk.acc.resize(sq.metrics.size());
        bk.count++;
        for (size_t i = 0; i < sq.metrics.size(); i++) bk.acc[i].add(full.find(sq.metrics[i].second));
      }
    }

    Json total = Json::obj();
    total.set("count", Json::num((double)tot.count));
    for (size_t i = 0; i < sq.metrics.size(); i++) total.set(metricKeys[i], tot.acc[i].value(sq.metrics[i].first));

    Json rows = Json::arr();
    if (!gf) {
      rows.push(total);
    } else {
      std::vector<std::pair<GroupKey, Json>> items;
      items.reserve(groups.size());
      for (auto& kv : groups) {
        Json r = Json::obj();
        r.set(gf->name, groupKeyToJson(kv.first));
        r.set("count", Json::num((double)kv.second.count));
        for (size_t i = 0; i < sq.metrics.size(); i++) r.set(metricKeys[i], kv.second.acc[i].value(sq.metrics[i].first));
        items.push_back({kv.first, std::move(r)});
      }
      std::sort(items.begin(), items.end(), [&](const std::pair<GroupKey, Json>& a, const std::pair<GroupKey, Json>& b) {
        int c = 0;
        if (sq.orderKey == "group") {
          c = (a.first < b.first) ? -1 : (b.first < a.first) ? 1 : 0;
        } else {
          c = jsonValCmp(a.second.find(sq.orderKey), b.second.find(sq.orderKey));
        }
        if (c != 0) return sq.desc ? (c > 0) : (c < 0);
        return a.first < b.first;
      });
      for (size_t i = 0; i < items.size() && (long)i < sq.limit; i++) rows.push(std::move(items[i].second));
    }
    Json out = Json::obj();
    out.set("group", gf ? Json::str(gf->name) : Json::null());
    out.set("by", sq.groupBy.empty() ? Json::null() : Json::str(sq.groupBy));
    out.set("rows", std::move(rows));
    out.set("total", std::move(total));
    return ok(200, out);
  }

  Response list(const App& app, const Model& m, const Request& rq, const std::vector<ListQuery::Filter>& extraFilters = {}) {
    ListQuery lq;
    std::vector<ComputedFilter> cfs;
    for (auto& ef : extraFilters) lq.filters.push_back(ef);
    auto fm = rq.query.find("format");
    bool csv = fm != rq.query.end() && fm->second == "csv";
    if (fm != rq.query.end() && !csv && fm->second != "json") return fail(400, "invalid_param", "format debe ser json o csv");
    long maxLimit = csv ? 100000 : 200;
    if (csv) lq.limit = maxLimit;
    auto it = rq.query.find("limit");
    if (it != rq.query.end()) {
      if (!parseInt(it->second, lq.limit) || lq.limit < 1) return fail(400, "invalid_param", "limit debe ser un entero ≥ 1");
      if (lq.limit > maxLimit) lq.limit = maxLimit;
    }
    it = rq.query.find("offset");
    if (it != rq.query.end() && !parseInt(it->second, lq.offset)) return fail(400, "invalid_param", "offset debe ser un entero ≥ 0");
    it = rq.query.find("search");
    if (it != rq.query.end()) lq.search = it->second.substr(0, 200);
    bool orderComputed = false;
    it = rq.query.find("order");
    if (it != rq.query.end() && !it->second.empty()) {
      std::string o = it->second;
      size_t c = o.find(':');
      if (c != std::string::npos) { lq.desc = o.substr(c + 1) == "desc"; o = o.substr(0, c); }
      if (!o.empty() && o[0] == '-') { lq.desc = true; o = o.substr(1); }
      if (o != "id" && !m.find(o)) return fail(400, "invalid_param", "no se puede ordenar por '" + o + "'");
      if (const Field* cf = m.find(o)) if (cf->computed) orderComputed = true;
      lq.orderCol = o;
    }
    { Response e; if (!parseFilters(m, rq, lq, cfs, e)) return e; }
    Json page;
    if (!orderComputed && cfs.empty()) {
      page = db_->list(m, lq);
      for (auto& kv : page.o) if (kv.first == "data") for (auto& r : kv.second.a) r = withComputedRow(app, m, r);
    } else {
      auto stored = db_->scanRows(m, lq);
      std::vector<Json> matched;
      matched.reserve(stored.size());
      for (auto& r : stored) {
        Json full = withComputedRow(app, m, r);
        if (matchesComputed(full, cfs)) matched.push_back(std::move(full));
      }
      std::sort(matched.begin(), matched.end(), [&](const Json& a, const Json& b) {
        return lessRow(a, b, lq.orderCol, lq.desc);
      });
      long long total = (long long)matched.size();
      Json data = Json::arr();
      long long start = std::min<long long>(lq.offset, total);
      long long end = std::min<long long>(total, start + lq.limit);
      for (long long i = start; i < end; i++) data.push(std::move(matched[(size_t)i]));
      page = Json::obj();
      page.set("data", std::move(data));
      page.set("total", Json::num((double)total));
      page.set("limit", Json::num((double)lq.limit));
      page.set("offset", Json::num((double)lq.offset));
    }
    if (csv) return toCsv(m, page);
    return ok(200, page);
  }
};

}  // namespace dpx
