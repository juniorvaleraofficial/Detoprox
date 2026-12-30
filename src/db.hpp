// Detoprox — capa SQLite: migración aditiva y CRUD genérico. Todo con consultas parametrizadas.
#pragma once
#include <sqlite3.h>

#include <cstdlib>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

#include "dtp.hpp"
#include "json.hpp"

namespace dpx {

struct DbError : std::runtime_error {
  bool constraint;  // cualquier violación de restricción
  bool fk;          // violación de clave foránea (referencia inexistente o registro en uso)
  DbError(const std::string& m, bool c, bool f = false) : std::runtime_error(m), constraint(c), fk(f) {}
};

// Violación de una regla entre registros (p. ej. no_overlap). `index` = fila de una importación (0-based) o -1.
struct RuleError : std::runtime_error {
  std::string field;
  int index;
  RuleError(const std::string& m, const std::string& f, int i = -1) : std::runtime_error(m), field(f), index(i) {}
};

struct UserRow { std::string name, role, created; bool hasPassword = false; long long tokenExpires = 0; };
struct UserAuth { std::string name, role, salt, hash; unsigned iter = 0; };   // datos para comprobar una contraseña

// Valor a enlazar en una consulta.
struct Param {
  enum K { I, D, T, N } k = N;
  long long i = 0;
  double d = 0;
  std::string t;
  static Param Int(long long v) { Param p; p.k = I; p.i = v; return p; }
  static Param Dbl(double v) { Param p; p.k = D; p.d = v; return p; }
  static Param Txt(std::string v) { Param p; p.k = T; p.t = std::move(v); return p; }
  static Param Null() { return Param(); }
};

struct ListQuery {
  long limit = 20, offset = 0;
  std::string search;
  std::string orderCol = "id";
  bool desc = false;
  struct Filter { std::string col, op; Param val; };    // op: "=", ">=" o "<="
  std::vector<Filter> filters;
};

// Resumen: recuento y agregados (suma, promedio, mínimo, máximo) con o sin agrupar por un campo.
struct SummaryQuery {
  ListQuery base;                                           // búsqueda y filtros, igual que el listado
  std::string groupField, groupBy;                          // groupBy: "" | "day" | "month" | "year" (para date/datetime)
  std::vector<std::pair<std::string, std::string>> metrics; // (sum|avg|min|max, campo)
  std::string orderKey = "group";                           // group | count | <fn>_<campo>
  bool desc = false;
  long limit = 100;
};

class Database {
 public:
  explicit Database(const std::string& path) {
    int rc = sqlite3_open_v2(path.c_str(), &db_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr);
    if (rc != SQLITE_OK) {
      std::string m = db_ ? sqlite3_errmsg(db_) : "sin memoria";
      if (db_) sqlite3_close(db_);
      throw std::runtime_error("no se pudo abrir la base de datos '" + path + "': " + m);
    }
    sqlite3_busy_timeout(db_, 5000);
    exec("PRAGMA journal_mode=WAL");
    exec("PRAGMA foreign_keys=ON");
    // Usuarios con rol. Solo se guarda el hash SHA-256 del token (nunca el token).
    exec("CREATE TABLE IF NOT EXISTS _dpx_users (name TEXT PRIMARY KEY, role TEXT NOT NULL, token_hash TEXT NOT NULL UNIQUE, created TEXT NOT NULL, "
         "pass_salt TEXT, pass_hash TEXT, pass_iter INTEGER, token_expires INTEGER)");
    {  // migración aditiva desde 0.9 / 0.10: añade columnas de contraseña y caducidad del token
      auto have = columns("_dpx_users");
      for (const char* col : {"pass_salt TEXT", "pass_hash TEXT", "pass_iter INTEGER", "token_expires INTEGER"}) {
        std::string n = std::string(col).substr(0, std::string(col).find(' '));
        if (std::find(have.begin(), have.end(), n) == have.end()) exec(std::string("ALTER TABLE _dpx_users ADD COLUMN ") + col);
      }
    }
    // Sesiones de inicio de sesión: solo el hash del token y cuándo caduca (segundos Unix).
    exec("CREATE TABLE IF NOT EXISTS _dpx_sessions (token_hash TEXT PRIMARY KEY, user TEXT NOT NULL, expires INTEGER NOT NULL)");
    // Registro persistente de auditoría (sin contraseñas ni tokens).
    exec("CREATE TABLE IF NOT EXISTS _dpx_audit (id INTEGER PRIMARY KEY AUTOINCREMENT, ts TEXT NOT NULL, actor TEXT NOT NULL, role TEXT NOT NULL, "
         "ip TEXT NOT NULL, action TEXT NOT NULL, resource TEXT NOT NULL, record_id INTEGER, detail TEXT)");
    exec("CREATE INDEX IF NOT EXISTS ix_dpx_audit_ts ON _dpx_audit(id DESC)");
  }
  ~Database() { if (db_) sqlite3_close(db_); }
  Database(const Database&) = delete;
  Database& operator=(const Database&) = delete;

  // Crea tablas que faltan y AÑADE columnas nuevas (nunca borra ni modifica datos existentes).
  void migrate(const App& app, std::vector<std::string>* log = nullptr) {
    std::lock_guard<std::mutex> g(mu_);
    for (auto& m : app.models) {
      std::string t = q(m.route);
      std::string sql = "CREATE TABLE IF NOT EXISTS " + t + " (id INTEGER PRIMARY KEY AUTOINCREMENT";
      for (auto& f : m.fields) if (!f.computed) sql += ", " + q(f.name) + " " + sqlType(f.type) + refClause(app, f) + (f.required ? " NOT NULL" : "") + (f.unique ? " UNIQUE" : "");
      sql += ")";
      exec(sql);
      auto cols = columns(m.route);
      for (auto& f : m.fields) {
        if (f.computed) continue;  // los campos calculados no son columnas
        bool have = false;
        for (auto& c : cols) if (c == f.name) have = true;
        if (have) continue;
        exec("ALTER TABLE " + t + " ADD COLUMN " + q(f.name) + " " + sqlType(f.type) + refClause(app, f));
        if (f.unique) exec("CREATE UNIQUE INDEX IF NOT EXISTS " + q("ux_" + m.route + "_" + f.name) + " ON " + t + "(" + q(f.name) + ")");
        if (log) log->push_back("columna añadida: " + m.route + "." + f.name);
      }
      for (auto& f : m.fields)
        if (!f.computed && f.type == Type::Ref)
          exec("CREATE INDEX IF NOT EXISTS " + q("ix_" + m.route + "_" + f.name) + " ON " + t + "(" + q(f.name) + ")");
      for (auto& u : m.uniques) {
        std::string name = "ux_" + m.route, cols, lst;
        for (auto& fn : u.fields) { name += "_" + fn; cols += (cols.empty() ? "" : ",") + q(fn); lst += (lst.empty() ? "" : ", ") + fn; }
        try { exec("CREATE UNIQUE INDEX IF NOT EXISTS " + q(name) + " ON " + t + "(" + cols + ")"); }
        catch (const DbError& e) {
          throw DbError("no se pudo crear unique(" + lst + ") en '" + m.route + "': ya hay registros con valores repetidos (" + e.what() + ")", false);
        }
      }
    }
  }

  Json list(const Model& m, const ListQuery& lq) {
    std::lock_guard<std::mutex> g(mu_);
    std::vector<Param> params;
    std::string where = buildWhere(m, lq, params);

    long long total = 0;
    {
      Stmt st(db_, "SELECT COUNT(*) FROM " + q(m.route) + where);
      bind(st, params);
      if (st.step() == SQLITE_ROW) total = sqlite3_column_int64(st.s, 0);
    }
    std::string sql = select(m) + " FROM " + q(m.route) + where + " ORDER BY " + q(lq.orderCol) + (lq.desc ? " DESC" : " ASC") +
                      ", id ASC LIMIT ? OFFSET ?";
    params.push_back(Param::Int(lq.limit));
    params.push_back(Param::Int(lq.offset));
    Stmt st(db_, sql);
    bind(st, params);
    Json data = Json::arr();
    while (st.step() == SQLITE_ROW) data.push(row(m, st.s));
    Json out = Json::obj();
    out.set("data", std::move(data));
    out.set("total", Json::num((double)total));
    out.set("limit", Json::num((double)lq.limit));
    out.set("offset", Json::num((double)lq.offset));
    return out;
  }

  std::vector<Json> scanRows(const Model& m, const ListQuery& storedLq) {
    std::lock_guard<std::mutex> g(mu_);
    std::vector<Param> params;
    std::string where = buildWhere(m, storedLq, params);
    std::string sql = select(m) + " FROM " + q(m.route) + where + " ORDER BY id ASC";
    Stmt st(db_, sql);
    bind(st, params);
    std::vector<Json> rows;
    while (st.step() == SQLITE_ROW) rows.push_back(row(m, st.s));
    return rows;
  }

  Json summary(const Model& m, const SummaryQuery& sq) {
    std::lock_guard<std::mutex> g(mu_);
    std::vector<Param> params;
    std::string where = buildWhere(m, sq.base, params);
    const Field* gf = sq.groupField.empty() ? nullptr : m.find(sq.groupField);
    std::string gexpr = "NULL";
    if (gf) {
      gexpr = q(gf->name);
      if (!sq.groupBy.empty()) gexpr = "substr(" + gexpr + ",1," + std::to_string(sq.groupBy == "day" ? 10 : sq.groupBy == "month" ? 7 : 4) + ")";
    }
    std::string aggs, keys;  // aggs: ", SUM(x) AS m0, ..."
    std::vector<std::string> metricKeys;
    for (size_t i = 0; i < sq.metrics.size(); i++) {
      std::string fn = sq.metrics[i].first;
      for (auto& c : fn) c = (char)std::toupper((unsigned char)c);
      aggs += ", " + fn + "(" + q(sq.metrics[i].second) + ") AS m" + std::to_string(i);
      metricKeys.push_back(sq.metrics[i].first + "_" + sq.metrics[i].second);
    }
    std::string order = "g";
    if (sq.orderKey == "count") order = "n";
    for (size_t i = 0; i < metricKeys.size(); i++) if (sq.orderKey == metricKeys[i]) order = "m" + std::to_string(i);
    std::string sql = "SELECT " + gexpr + " AS g, COUNT(*) AS n" + aggs + " FROM " + q(m.route) + where + (gf ? " GROUP BY g" : "") +
                      " ORDER BY " + order + (sq.desc ? " DESC" : " ASC") + ", g ASC LIMIT ?";
    std::vector<Param> ps = params;
    ps.push_back(Param::Int(sq.limit));
    auto num = [](sqlite3_stmt* st, int c) {
      switch (sqlite3_column_type(st, c)) {
        case SQLITE_NULL: return Json::null();
        case 1 /* SQLITE_INTEGER */: return Json::num((double)sqlite3_column_int64(st, c));
        case 3 /* SQLITE_TEXT */: return Json::str((const char*)sqlite3_column_text(st, c));  // min/max de una fecha
        default: return Json::num(sqlite3_column_double(st, c));
      }
    };
    Json rows = Json::arr();
    {
      Stmt st(db_, sql);
      bind(st, ps);
      while (st.step() == SQLITE_ROW) {
        Json r = Json::obj();
        if (gf) {
          Json gv;
          if (sqlite3_column_type(st.s, 0) == SQLITE_NULL) gv = Json::null();
          else if (!sq.groupBy.empty()) gv = Json::str((const char*)sqlite3_column_text(st.s, 0));
          else switch (gf->type) {
            case Type::Bool: gv = Json::boolean(sqlite3_column_int64(st.s, 0) != 0); break;
            case Type::Int: case Type::Ref: gv = Json::num((double)sqlite3_column_int64(st.s, 0)); break;
            case Type::Decimal: gv = Json::num(sqlite3_column_double(st.s, 0)); break;
            default: gv = Json::str((const char*)sqlite3_column_text(st.s, 0));
          }
          r.set(gf->name, std::move(gv));
        }
        r.set("count", Json::num((double)sqlite3_column_int64(st.s, 1)));
        for (size_t i = 0; i < metricKeys.size(); i++) r.set(metricKeys[i], num(st.s, 2 + (int)i));
        rows.push(std::move(r));
      }
    }
    Json total = Json::obj();  // totales de todo lo filtrado (sin agrupar)
    {
      Stmt st(db_, "SELECT COUNT(*)" + aggs.substr(0) + " FROM " + q(m.route) + where);
      bind(st, params);
      if (st.step() == SQLITE_ROW) {
        total.set("count", Json::num((double)sqlite3_column_int64(st.s, 0)));
        for (size_t i = 0; i < metricKeys.size(); i++) total.set(metricKeys[i], num(st.s, 1 + (int)i));
      }
    }
    Json out = Json::obj();
    out.set("group", gf ? Json::str(gf->name) : Json::null());
    out.set("by", sq.groupBy.empty() ? Json::null() : Json::str(sq.groupBy));
    out.set("rows", std::move(rows));
    out.set("total", std::move(total));
    return out;
  }

  bool get(const Model& m, long long id, Json& out) {
    std::lock_guard<std::mutex> g(mu_);
    return getLocked(m, id, out);
  }

  using Values = std::vector<std::pair<const Field*, Param>>;

  long long insert(const Model& m, const Values& vals) {
    std::lock_guard<std::mutex> g(mu_);
    return insertLocked(m, vals);
  }

  // Inserta todas las filas o ninguna (una sola transacción).
  void insertMany(const Model& m, const std::vector<Values>& rows) {
    std::lock_guard<std::mutex> g(mu_);
    exec("BEGIN IMMEDIATE");
    try {
      for (size_t i = 0; i < rows.size(); i++) insertLocked(m, rows[i], (int)i);
      exec("COMMIT");
    } catch (...) {
      try { exec("ROLLBACK"); } catch (...) {}
      throw;
    }
  }

  // ---------------- usuarios ----------------
  bool addUser(const std::string& name, const std::string& role, const std::string& hash, long long tokenExpires = 0) {
    std::lock_guard<std::mutex> g(mu_);
    {
      Stmt chk(db_, "SELECT 1 FROM _dpx_users WHERE name=?");
      bind(chk, {Param::Txt(name)});
      if (chk.step() == SQLITE_ROW) return false;
    }
    Stmt st(db_, "INSERT INTO _dpx_users (name, role, token_hash, created, token_expires) VALUES (?, ?, ?, datetime('now'), ?)");
    bind(st, {Param::Txt(name), Param::Txt(role), Param::Txt(hash), tokenExpires > 0 ? Param::Int(tokenExpires) : Param::Null()});
    st.stepDone();
    return true;
  }
  bool setUserToken(const std::string& name, const std::string& hash, long long tokenExpires = 0) {
    std::lock_guard<std::mutex> g(mu_);
    Stmt st(db_, "UPDATE _dpx_users SET token_hash=?, token_expires=? WHERE name=?");
    bind(st, {Param::Txt(hash), tokenExpires > 0 ? Param::Int(tokenExpires) : Param::Null(), Param::Txt(name)});
    st.stepDone();
    return sqlite3_changes(db_) > 0;
  }
  bool removeUser(const std::string& name) {
    std::lock_guard<std::mutex> g(mu_);
    {
      Stmt ss(db_, "DELETE FROM _dpx_sessions WHERE user=?");
      bind(ss, {Param::Txt(name)});
      ss.stepDone();
    }
    Stmt st(db_, "DELETE FROM _dpx_users WHERE name=?");
    bind(st, {Param::Txt(name)});
    st.stepDone();
    return sqlite3_changes(db_) > 0;
  }
  std::vector<UserRow> listUsers() {
    std::lock_guard<std::mutex> g(mu_);
    std::vector<UserRow> out;
    Stmt st(db_, "SELECT name, role, created, pass_hash IS NOT NULL, token_expires FROM _dpx_users ORDER BY name");
    while (st.step() == SQLITE_ROW) {
      UserRow u{(const char*)sqlite3_column_text(st.s, 0), (const char*)sqlite3_column_text(st.s, 1), (const char*)sqlite3_column_text(st.s, 2)};
      u.hasPassword = sqlite3_column_int64(st.s, 3) != 0;
      u.tokenExpires = sqlite3_column_type(st.s, 4) == SQLITE_NULL ? 0 : sqlite3_column_int64(st.s, 4);
      out.push_back(u);
    }
    return out;
  }
  bool userByHash(const std::string& hash, std::string& name, std::string& role, long long now = 0) {
    std::lock_guard<std::mutex> g(mu_);
    Stmt st(db_, now > 0
                     ? "SELECT name, role FROM _dpx_users WHERE token_hash=? AND (token_expires IS NULL OR token_expires > ?)"
                     : "SELECT name, role FROM _dpx_users WHERE token_hash=?");
    if (now > 0) bind(st, {Param::Txt(hash), Param::Int(now)});
    else bind(st, {Param::Txt(hash)});
    if (st.step() != SQLITE_ROW) return false;
    name = (const char*)sqlite3_column_text(st.s, 0);
    role = (const char*)sqlite3_column_text(st.s, 1);
    return true;
  }

  // ---------------- auditoría persistente ----------------
  void logAudit(const std::string& actor, const std::string& role, const std::string& ip,
                const std::string& action, const std::string& resource, long long recordId, const std::string& detail) {
    std::lock_guard<std::mutex> g(mu_);
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    dpxGmtime(&t, &tm);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    Stmt st(db_, "INSERT INTO _dpx_audit (ts, actor, role, ip, action, resource, record_id, detail) VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
    bind(st, {Param::Txt(buf), Param::Txt(actor), Param::Txt(role), Param::Txt(ip),
              Param::Txt(action), Param::Txt(resource), recordId > 0 ? Param::Int(recordId) : Param::Null(), Param::Txt(detail)});
    st.stepDone();
  }

  Json listAudit(long limit, long offset, const std::string& actor = "", const std::string& action = "", const std::string& resource = "") {
    std::lock_guard<std::mutex> g(mu_);
    std::string where;
    std::vector<Param> ps;
    auto addF = [&](const char* col, const std::string& val) {
      if (val.empty()) return;
      where += where.empty() ? " WHERE " : " AND ";
      where += std::string(col) + " = ?";
      ps.push_back(Param::Txt(val));
    };
    addF("actor", actor);
    addF("action", action);
    addF("resource", resource);
    long long total = 0;
    {
      Stmt st(db_, "SELECT COUNT(*) FROM _dpx_audit" + where);
      bind(st, ps);
      if (st.step() == SQLITE_ROW) total = sqlite3_column_int64(st.s, 0);
    }
    std::vector<Param> p2 = ps;
    p2.push_back(Param::Int(limit));
    p2.push_back(Param::Int(offset));
    Stmt st(db_, "SELECT id, ts, actor, role, ip, action, resource, record_id, detail FROM _dpx_audit" + where + " ORDER BY id DESC LIMIT ? OFFSET ?");
    bind(st, p2);
    Json data = Json::arr();
    while (st.step() == SQLITE_ROW) {
      Json r = Json::obj();
      r.set("id", Json::num((double)sqlite3_column_int64(st.s, 0)));
      r.set("ts", Json::str((const char*)sqlite3_column_text(st.s, 1)));
      r.set("actor", Json::str((const char*)sqlite3_column_text(st.s, 2)));
      r.set("role", Json::str((const char*)sqlite3_column_text(st.s, 3)));
      r.set("ip", Json::str((const char*)sqlite3_column_text(st.s, 4)));
      r.set("action", Json::str((const char*)sqlite3_column_text(st.s, 5)));
      r.set("resource", Json::str((const char*)sqlite3_column_text(st.s, 6)));
      r.set("record_id", sqlite3_column_type(st.s, 7) == SQLITE_NULL ? Json::null() : Json::num((double)sqlite3_column_int64(st.s, 7)));
      r.set("detail", sqlite3_column_type(st.s, 8) == SQLITE_NULL ? Json::str("") : Json::str((const char*)sqlite3_column_text(st.s, 8)));
      data.push(std::move(r));
    }
    Json out = Json::obj();
    out.set("data", std::move(data));
    out.set("total", Json::num((double)total));
    out.set("limit", Json::num((double)limit));
    out.set("offset", Json::num((double)offset));
    return out;
  }
  // Copia consistente de toda la base de datos a `dest` (que no debe existir). Es seguro hacerlo con el servidor en marcha.
  void backupTo(const std::string& dest) {
    std::lock_guard<std::mutex> g(mu_);
    Stmt st(db_, "VACUUM INTO ?");
    bind(st, {Param::Txt(dest)});
    st.stepDone();
  }

  // "ok" si el archivo es una base de datos SQLite íntegra; si no, el primer problema que encuentra.
  static std::string integrityCheck(const std::string& path) {
    sqlite3* h = nullptr;
    if (sqlite3_open_v2(path.c_str(), &h, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
      std::string m = h ? sqlite3_errmsg(h) : "sin memoria";
      if (h) sqlite3_close(h);
      return "no se pudo abrir: " + m;
    }
    std::string res = "no se pudo comprobar";
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(h, "PRAGMA integrity_check", -1, &st, nullptr) == SQLITE_OK) {
      if (sqlite3_step(st) == SQLITE_ROW) res = (const char*)sqlite3_column_text(st, 0);
      sqlite3_finalize(st);
    } else res = std::string("no es una base de datos SQLite válida: ") + sqlite3_errmsg(h);
    sqlite3_close(h);
    return res;
  }

  // ---- contraseñas y sesiones (inicio de sesión del panel) ----
  bool setUserPassword(const std::string& name, const std::string& salt, const std::string& hash, unsigned iter) {
    std::lock_guard<std::mutex> g(mu_);
    Stmt st(db_, "UPDATE _dpx_users SET pass_salt=?, pass_hash=?, pass_iter=? WHERE name=?");
    bind(st, {Param::Txt(salt), Param::Txt(hash), Param::Int(iter), Param::Txt(name)});
    st.stepDone();
    if (sqlite3_changes(db_) == 0) return false;
    Stmt ss(db_, "DELETE FROM _dpx_sessions WHERE user=?");  // cambiar la contraseña cierra las sesiones abiertas
    bind(ss, {Param::Txt(name)});
    ss.stepDone();
    return true;
  }
  // false si el usuario no existe o no tiene contraseña.
  bool userAuth(const std::string& name, UserAuth& out) {
    std::lock_guard<std::mutex> g(mu_);
    Stmt st(db_, "SELECT name, role, pass_salt, pass_hash, pass_iter FROM _dpx_users WHERE name=? AND pass_hash IS NOT NULL");
    bind(st, {Param::Txt(name)});
    if (st.step() != SQLITE_ROW) return false;
    out.name = (const char*)sqlite3_column_text(st.s, 0);
    out.role = (const char*)sqlite3_column_text(st.s, 1);
    out.salt = (const char*)sqlite3_column_text(st.s, 2);
    out.hash = (const char*)sqlite3_column_text(st.s, 3);
    out.iter = (unsigned)sqlite3_column_int64(st.s, 4);
    return true;
  }
  void createSession(const std::string& tokenHash, const std::string& user, long long expires, long long now) {
    std::lock_guard<std::mutex> g(mu_);
    {
      Stmt gc(db_, "DELETE FROM _dpx_sessions WHERE expires < ?");  // limpia las caducadas
      bind(gc, {Param::Int(now)});
      gc.stepDone();
    }
    Stmt st(db_, "INSERT INTO _dpx_sessions (token_hash, user, expires) VALUES (?, ?, ?)");
    bind(st, {Param::Txt(tokenHash), Param::Txt(user), Param::Int(expires)});
    st.stepDone();
  }
  bool sessionUser(const std::string& tokenHash, long long now, std::string& name, std::string& role) {
    std::lock_guard<std::mutex> g(mu_);
    Stmt st(db_, "SELECT u.name, u.role FROM _dpx_sessions s JOIN _dpx_users u ON u.name = s.user WHERE s.token_hash=? AND s.expires > ?");
    bind(st, {Param::Txt(tokenHash), Param::Int(now)});
    if (st.step() != SQLITE_ROW) return false;
    name = (const char*)sqlite3_column_text(st.s, 0);
    role = (const char*)sqlite3_column_text(st.s, 1);
    return true;
  }
  void deleteSession(const std::string& tokenHash) {
    std::lock_guard<std::mutex> g(mu_);
    Stmt st(db_, "DELETE FROM _dpx_sessions WHERE token_hash=?");
    bind(st, {Param::Txt(tokenHash)});
    st.stepDone();
  }

  bool hasUsers() {
    std::lock_guard<std::mutex> g(mu_);
    Stmt st(db_, "SELECT 1 FROM _dpx_users LIMIT 1");
    return st.step() == SQLITE_ROW;
  }

  bool exists(const Model& m, long long id) {
    std::lock_guard<std::mutex> g(mu_);
    Json tmp;
    return getLocked(m, id, tmp);
  }

  double childAgg(const Model& cm, const std::string& refCol, long long parentId, const std::string& sumCol = "") {
    if (parentId <= 0) return 0.0;
    std::lock_guard<std::mutex> g(mu_);
    std::string sql = sumCol.empty()
                          ? "SELECT COUNT(*) FROM " + q(cm.route) + " WHERE " + q(refCol) + " = ?"
                          : "SELECT COALESCE(SUM(" + q(sumCol) + "), 0) FROM " + q(cm.route) + " WHERE " + q(refCol) + " = ?";
    Stmt st(db_, sql);
    bind(st, {Param::Int(parentId)});
    if (st.step() == SQLITE_ROW) return sqlite3_column_double(st.s, 0);
    return 0.0;
  }

  bool update(const Model& m, long long id, const std::vector<std::pair<const Field*, Param>>& vals) {
    std::lock_guard<std::mutex> g(mu_);
    Json tmp;
    if (!getLocked(m, id, tmp)) return false;
    if (vals.empty()) return true;
    if (!m.overlaps.empty() || !m.maxRules.empty()) {
      PMap vm;
      for (auto& f : m.fields) if (!f.computed) if (const Json* j = tmp.find(f.name)) vm[f.name] = paramOf(f, *j);
      for (auto& v : vals) vm[v.first->name] = v.second;
      if (!m.overlaps.empty()) checkOverlaps(m, vm, id, -1);
      if (!m.maxRules.empty()) checkMaxRules(m, vm, id, -1);
    }
    std::string set;
    std::vector<Param> ps;
    for (auto& v : vals) { set += (set.empty() ? "" : ",") + q(v.first->name) + "=?"; ps.push_back(v.second); }
    ps.push_back(Param::Int(id));
    Stmt st(db_, "UPDATE " + q(m.route) + " SET " + set + " WHERE id=?");
    bind(st, ps);
    st.stepDone();
    return true;
  }

  bool remove(const Model& m, long long id) {
    std::lock_guard<std::mutex> g(mu_);
    Stmt st(db_, "DELETE FROM " + q(m.route) + " WHERE id=?");
    bind(st, {Param::Int(id)});
    st.stepDone();
    return sqlite3_changes(db_) > 0;
  }

  // Elimina un registro aplicando on_delete (restrict, set_null, cascade) dentro de una única transacción.
  bool remove(const App& app, const Model& m, long long id) {
    std::lock_guard<std::mutex> g(mu_);
    exec("BEGIN IMMEDIATE");
    try {
      std::set<std::pair<std::string, long long>> visiting;
      bool ok = removeLocked(app, m, id, 0, visiting);
      exec("COMMIT");
      return ok;
    } catch (...) {
      try { exec("ROLLBACK"); } catch (...) {}
      throw;
    }
  }

 private:
  sqlite3* db_ = nullptr;
  std::mutex mu_;

  bool removeLocked(const App& app, const Model& m, long long id, int depth, std::set<std::pair<std::string, long long>>& visiting) {
    if (depth > 32) throw DbError("demasiados niveles de borrado en cascada (posible ciclo)", true, true);
    auto key = std::make_pair(m.route, id);
    if (visiting.count(key)) return true;
    Json tmp;
    if (!getLocked(m, id, tmp)) return false;
    visiting.insert(key);
    for (auto& cm : app.models) {
      for (auto& cf : cm.fields) {
        if (cf.computed || cf.type != Type::Ref || cf.refModel != m.name) continue;
        if (cf.onDelete == OnDelete::Restrict) {
          Stmt chk(db_, "SELECT id FROM " + q(cm.route) + " WHERE " + q(cf.name) + " = ? LIMIT 1");
          bind(chk, {Param::Int(id)});
          if (chk.step() == SQLITE_ROW) {
            long long otherId = sqlite3_column_int64(chk.s, 0);
            if (!(cm.route == m.route && otherId == id)) {
              throw DbError("no se puede eliminar: otros registros en '" + cm.name + "' dependen de este", true, true);
            }
          }
        } else if (cf.onDelete == OnDelete::SetNull) {
          Stmt up(db_, "UPDATE " + q(cm.route) + " SET " + q(cf.name) + " = NULL WHERE " + q(cf.name) + " = ?");
          bind(up, {Param::Int(id)});
          up.stepDone();
        } else if (cf.onDelete == OnDelete::Cascade) {
          std::vector<long long> childIds;
          {
            Stmt sel(db_, "SELECT id FROM " + q(cm.route) + " WHERE " + q(cf.name) + " = ?");
            bind(sel, {Param::Int(id)});
            while (sel.step() == SQLITE_ROW) {
              long long cid = sqlite3_column_int64(sel.s, 0);
              if (!(cm.route == m.route && cid == id)) childIds.push_back(cid);
            }
          }
          for (long long cid : childIds) removeLocked(app, cm, cid, depth + 1, visiting);
        }
      }
    }
    Stmt st(db_, "DELETE FROM " + q(m.route) + " WHERE id=?");
    bind(st, {Param::Int(id)});
    st.stepDone();
    return sqlite3_changes(db_) > 0;
  }

  struct Stmt {
    sqlite3_stmt* s = nullptr;
    sqlite3* db;
    Stmt(sqlite3* d, const std::string& sql) : db(d) {
      if (sqlite3_prepare_v2(d, sql.c_str(), -1, &s, nullptr) != SQLITE_OK)
        throw DbError(std::string("SQL inválido: ") + sqlite3_errmsg(d), false);
    }
    ~Stmt() { if (s) sqlite3_finalize(s); }
    int step() {
      int rc = sqlite3_step(s);
      if (rc != SQLITE_ROW && rc != SQLITE_DONE) fail(rc);
      return rc;
    }
    void stepDone() { step(); }
    [[noreturn]] void fail(int) {
      int ext = sqlite3_extended_errcode(db);
      throw DbError(sqlite3_errmsg(db), (ext & 0xFF) == SQLITE_CONSTRAINT, ext == 787 /* SQLITE_CONSTRAINT_FOREIGNKEY */);
    }
  };

  static std::string q(const std::string& id) { return "\"" + id + "\""; }  // los identificadores ya fueron validados por el parser
  static const char* sqlType(Type t) {
    switch (t) {
      case Type::Int: case Type::Bool: case Type::Ref: return "INTEGER";
      case Type::Decimal: return "REAL";
      case Type::Text: case Type::Date: case Type::DateTime: case Type::Enum: return "TEXT";
    }
    return "TEXT";
  }
  static std::string refClause(const App& app, const Field& f) {
    if (f.type != Type::Ref) return "";
    const Model* t = app.findModel(f.refModel);
    if (!t) return "";
    std::string c = " REFERENCES " + q(t->route) + "(id)";
    if (f.onDelete == OnDelete::Cascade) c += " ON DELETE CASCADE";
    else if (f.onDelete == OnDelete::SetNull) c += " ON DELETE SET NULL";
    return c;
  }
  void exec(const std::string& sql) {
    char* err = nullptr;
    if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
      std::string m = err ? err : "?";
      sqlite3_free(err);
      throw DbError(m, false);
    }
  }
  std::vector<std::string> columns(const std::string& table) {
    std::vector<std::string> out;
    Stmt st(db_, "PRAGMA table_info(" + q(table) + ")");
    while (st.step() == SQLITE_ROW) out.push_back((const char*)sqlite3_column_text(st.s, 1));
    return out;
  }
  static void bind(Stmt& st, const std::vector<Param>& ps) {
    int i = 1;
    for (auto& p : ps) {
      switch (p.k) {
        case Param::I: sqlite3_bind_int64(st.s, i, p.i); break;
        case Param::D: sqlite3_bind_double(st.s, i, p.d); break;
        case Param::T: sqlite3_bind_text(st.s, i, p.t.c_str(), (int)p.t.size(), SQLITE_TRANSIENT); break;
        case Param::N: sqlite3_bind_null(st.s, i); break;
      }
      i++;
    }
  }
  static std::string select(const Model& m) {
    std::string s = "SELECT id";
    for (auto& f : m.fields) if (!f.computed) s += "," + q(f.name);
    return s;
  }
  static Json row(const Model& m, sqlite3_stmt* st) {
    Json o = Json::obj();
    o.set("id", Json::num((double)sqlite3_column_int64(st, 0)));
    int c = 1;
    for (auto& f : m.fields) {
      if (f.computed) continue;  // se calcula al responder, no se guarda
      if (sqlite3_column_type(st, c) == SQLITE_NULL) o.set(f.name, Json::null());
      else switch (f.type) {
        case Type::Int: case Type::Ref: o.set(f.name, Json::num((double)sqlite3_column_int64(st, c))); break;
        case Type::Decimal: o.set(f.name, Json::num(sqlite3_column_double(st, c))); break;
        case Type::Bool: o.set(f.name, Json::boolean(sqlite3_column_int64(st, c) != 0)); break;
        case Type::Text: case Type::Date: case Type::DateTime: case Type::Enum: o.set(f.name, Json::str(std::string((const char*)sqlite3_column_text(st, c), (size_t)sqlite3_column_bytes(st, c)))); break;
      }
      c++;
    }
    return o;
  }
  // WHERE común al listado y a los resúmenes (búsqueda en campos de texto + filtros); añade sus valores a `params`.
  std::string buildWhere(const Model& m, const ListQuery& lq, std::vector<Param>& params) {
    std::string where;
    auto add = [&](const std::string& c) { where += where.empty() ? " WHERE " : " AND "; where += c; };
    if (!lq.search.empty()) {
      std::string like = "%";
      for (char c : lq.search) { if (c == '%' || c == '_' || c == '\\') like += '\\'; like += c; }
      like += "%";
      std::string or_;
      for (auto& f : m.fields)
        if (f.type == Type::Text && !f.computed) { or_ += (or_.empty() ? "" : " OR ") + q(f.name) + " LIKE ? ESCAPE '\\'"; params.push_back(Param::Txt(like)); }
      if (!or_.empty()) add("(" + or_ + ")");
      else add("0");
    }
    for (auto& f : lq.filters) { add(q(f.col) + " " + f.op + " ?"); params.push_back(f.val); }
    return where;
  }

  using PMap = std::map<std::string, Param>;
  static Param paramOf(const Field& f, const Json& v) {
    if (v.isNull()) return Param::Null();
    switch (v.kind) {
      case Json::Bool: return Param::Int(v.b ? 1 : 0);
      case Json::Num: return (f.type == Type::Decimal) ? Param::Dbl(v.n) : Param::Int((long long)v.n);
      case Json::Str: return Param::Txt(v.s);
      default: return Param::Null();
    }
  }
  static double numOf(const Param& p) { return p.k == Param::I ? (double)p.i : p.d; }

  // no_overlap inicio, fin [per campos]: rangos semiabiertos [inicio, fin). Si algún valor es vacío la regla no se aplica.
  // Se ejecuta con el cerrojo de la base de datos ya tomado, igual que la inserción: la comprobación y el guardado son atómicos.
  void checkOverlaps(const Model& m, const PMap& vm, long long excludeId, int index) {
    for (auto& o : m.overlaps) {
      auto get = [&](const std::string& n) -> const Param* {
        auto it = vm.find(n);
        return (it == vm.end() || it->second.k == Param::N) ? nullptr : &it->second;
      };
      const Param* s = get(o.start);
      const Param* e = get(o.end);
      if (!s || !e) continue;
      std::vector<const Param*> g;
      bool skip = false;
      for (auto& n : o.per) { const Param* x = get(n); if (!x) { skip = true; break; } g.push_back(x); }
      if (skip) continue;
      bool ordered = s->k == Param::T ? s->t < e->t : numOf(*s) < numOf(*e);
      if (!ordered) continue;  // rango vacío o invertido: no hay nada que solapar (lo controla un check)
      if (!o.ignoreField.empty()) {  // el registro que se guarda está en un estado ignorado (p.ej. cancelada): no compite por el rango
        const Param* iv = get(o.ignoreField);
        if (iv && iv->k == Param::T && std::find(o.ignoreValues.begin(), o.ignoreValues.end(), iv->t) != o.ignoreValues.end()) continue;
      }
      std::string sql = "SELECT id FROM " + q(m.route) + " WHERE ";
      std::vector<Param> ps;
      for (size_t i = 0; i < o.per.size(); i++) { sql += q(o.per[i]) + " = ? AND "; ps.push_back(*g[i]); }
      sql += q(o.start) + " < ? AND " + q(o.end) + " > ?";
      ps.push_back(*e);
      ps.push_back(*s);
      if (!o.ignoreField.empty()) {  // los registros en un estado ignorado no cuentan como conflicto
        std::string qs;
        for (auto& v : o.ignoreValues) { qs += qs.empty() ? "?" : ",?"; ps.push_back(Param::Txt(v)); }
        sql += " AND (" + q(o.ignoreField) + " IS NULL OR " + q(o.ignoreField) + " NOT IN (" + qs + "))";
      }
      if (excludeId > 0) { sql += " AND id != ?"; ps.push_back(Param::Int(excludeId)); }
      sql += " LIMIT 1";
      Stmt st(db_, sql);
      bind(st, ps);
      if (st.step() == SQLITE_ROW) {
        long long other = sqlite3_column_int64(st.s, 0);
        throw RuleError(o.message.empty() ? "el rango " + o.start + "–" + o.end + " se solapa con el registro " + std::to_string(other) : o.message, o.start, index);
      }
    }
  }

  // max_count / max_sum: reglas agregadas atómicas dentro del mismo modelo.
  void checkMaxRules(const Model& m, const PMap& vm, long long excludeId, int index) {
    for (auto& mr : m.maxRules) {
      auto get = [&](const std::string& n) -> const Param* {
        auto it = vm.find(n);
        return (it == vm.end() || it->second.k == Param::N) ? nullptr : &it->second;
      };
      double curVal = 0;
      if (mr.isSum) {
        const Param* cv = get(mr.field);
        if (!cv) continue;
        curVal = numOf(*cv);
      }
      std::vector<const Param*> g;
      bool skip = false;
      for (auto& n : mr.per) { const Param* x = get(n); if (!x) { skip = true; break; } g.push_back(x); }
      if (skip) continue;
      if (!mr.ignoreField.empty()) {
        const Param* iv = get(mr.ignoreField);
        if (iv && iv->k == Param::T && std::find(mr.ignoreValues.begin(), mr.ignoreValues.end(), iv->t) != mr.ignoreValues.end()) continue;
      }
      std::string where;
      std::vector<Param> ps;
      auto addC = [&](const std::string& c) { where += where.empty() ? " WHERE " : " AND "; where += c; };
      for (size_t i = 0; i < mr.per.size(); i++) { addC(q(mr.per[i]) + " = ?"); ps.push_back(*g[i]); }
      if (!mr.ignoreField.empty()) {
        std::string qs;
        for (auto& v : mr.ignoreValues) { qs += qs.empty() ? "?" : ",?"; ps.push_back(Param::Txt(v)); }
        addC("(" + q(mr.ignoreField) + " IS NULL OR " + q(mr.ignoreField) + " NOT IN (" + qs + "))");
      }
      if (excludeId > 0) { addC("id != ?"); ps.push_back(Param::Int(excludeId)); }
      if (mr.isSum) {
        Stmt st(db_, "SELECT COALESCE(SUM(" + q(mr.field) + "), 0) FROM " + q(m.route) + where);
        bind(st, ps);
        double existing = 0;
        if (st.step() == SQLITE_ROW) existing = sqlite3_column_double(st.s, 0);
        if (existing + curVal > mr.maxSum + 1e-9) {
          throw RuleError(mr.message.empty() ? "la suma de '" + mr.field + "' supera el máximo permitido (" + Json::num(mr.maxSum).dump() + ")" : mr.message, mr.field, index);
        }
      } else {
        Stmt st(db_, "SELECT COUNT(*) FROM " + q(m.route) + where);
        bind(st, ps);
        long long existing = 0;
        if (st.step() == SQLITE_ROW) existing = sqlite3_column_int64(st.s, 0);
        if (existing + 1 > mr.maxCount) {
          throw RuleError(mr.message.empty() ? "se alcanzó el máximo de " + std::to_string(mr.maxCount) + " registro(s)" : mr.message, mr.per.empty() ? "" : mr.per[0], index);
        }
      }
    }
  }

  long long insertLocked(const Model& m, const Values& vals, int index = -1) {
    if (!m.overlaps.empty() || !m.maxRules.empty()) {
      PMap vm;
      for (auto& v : vals) vm[v.first->name] = v.second;
      if (!m.overlaps.empty()) checkOverlaps(m, vm, 0, index);
      if (!m.maxRules.empty()) checkMaxRules(m, vm, 0, index);
    }
    std::string cols, qs;
    std::vector<Param> ps;
    for (auto& v : vals) { cols += (cols.empty() ? "" : ",") + q(v.first->name); qs += qs.empty() ? "?" : ",?"; ps.push_back(v.second); }
    if (vals.empty()) {
      Stmt st(db_, "INSERT INTO " + q(m.route) + " DEFAULT VALUES");
      st.stepDone();
      return (long long)sqlite3_last_insert_rowid(db_);
    }
    Stmt st(db_, "INSERT INTO " + q(m.route) + " (" + cols + ") VALUES (" + qs + ")");
    bind(st, ps);
    st.stepDone();
    return (long long)sqlite3_last_insert_rowid(db_);
  }
  bool getLocked(const Model& m, long long id, Json& out) {
    Stmt st(db_, select(m) + " FROM " + q(m.route) + " WHERE id=?");
    bind(st, {Param::Int(id)});
    if (st.step() != SQLITE_ROW) return false;
    out = row(m, st.s);
    return true;
  }
};

}  // namespace dpx
