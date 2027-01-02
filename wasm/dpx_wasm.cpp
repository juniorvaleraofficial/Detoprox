// Detoprox — módulo WebAssembly (compilador, formateador, generadores y simulador en memoria).
#include <emscripten/emscripten.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "../src/version.hpp"
#include "../src/dtp.hpp"
#include "../src/fmt.hpp"
#include "../src/gen.hpp"
#include "../src/templates.hpp"
#include "../src/prompt.hpp"

namespace {

using namespace dpx;

std::string g_out;

const char* CRM_V12_TEMPLATE = R"DTP(# CRM comercial (v1.2+): propiedad por registro, guardas de flujo, agregados y topes.
app CrmComercial
db "crm.db"

roles vendedor, gerente

model Cuenta {
  nombre:       text required minlen(2)
  propietario:  text required owner
  estado:       enum("activa", "cerrada", "archivada") default "activa"
  motivo:       text
  num_ops:      int = child_count(Oportunidad)
  total_monto:  decimal = child_sum(Oportunidad, monto)

  flow estado {
    activa -> cerrada, archivada
    cerrada -> archivada
    on cerrada require total_monto > 0 message "Agrega al menos una oportunidad con monto antes de cerrar"
    on cerrada -> archivada require motivo != null and motivo != "" message "Indica el motivo para archivar la cuenta"
  }

  access {
    read   gerente
    read   own vendedor
    create vendedor, gerente
    update gerente
    update own vendedor
    delete own vendedor
  }
}

model Oportunidad {
  cuenta:      ref Cuenta required on_delete cascade
  titulo:      text required minlen(2)
  monto:       decimal required min(1)
  estado:      enum("abierta", "ganada", "perdida") default "abierta"
  cierre:      date
  propietario: text required owner

  flow estado {
    abierta -> ganada, perdida
    on ganada set cierre = today()
  }

  max_count 3 per cuenta ignoring estado perdida message "Máximo 3 oportunidades activas por cuenta"
  max_sum monto, 10000 per cuenta ignoring estado perdida message "El total activo por cuenta no puede superar 10000"

  access {
    read   gerente
    read   own vendedor
    create vendedor, gerente
    update gerente
    update own vendedor
    delete own vendedor
    enter  ganada vendedor, gerente
  }
}
)DTP";

std::string extractSuggestion(const std::string& msg) {
  const std::string key = "¿quisiste decir '";
  size_t a = msg.find(key);
  if (a == std::string::npos) return "";
  a += key.size();
  size_t b = msg.find('\'', a);
  if (b == std::string::npos) return "";
  return msg.substr(a, b - a);
}

Json makeDiagResult(const std::vector<Json>& diags) {
  Json res = Json::obj();
  res.set("ok", Json::boolean(false));
  Json arr = Json::arr();
  for (const auto& d : diags) arr.push(d);
  res.set("diagnostics", std::move(arr));
  return res;
}

Json diagFromParseError(const ParseError& e) {
  Json d = Json::obj();
  d.set("file", Json::str(e.file));
  d.set("line", Json::num(e.line));
  d.set("col", Json::num(e.col));
  d.set("message", Json::str(e.msg));
  std::string sug = extractSuggestion(e.msg);
  if (!sug.empty()) d.set("suggestion", Json::str(sug));
  return d;
}

Json diagFromMsg(const std::string& msg, int line = 1, int col = 1) {
  Json d = Json::obj();
  d.set("file", Json::str("playground.dpx"));
  d.set("line", Json::num(line));
  d.set("col", Json::num(col));
  d.set("message", Json::str(msg));
  return d;
}

std::string isoNow() {
  std::time_t now = std::time(nullptr);
  std::tm tmv{};
  dpxGmtime(&now, &tmv);
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
                tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
  return buf;
}

std::string lowerStr(std::string s) {
  for (char& c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

bool parsePositiveId(const std::string& s, long long& out) {
  if (s.empty()) return false;
  for (unsigned char c : s) if (!std::isdigit(c)) return false;
  try {
    size_t pos = 0;
    long long v = std::stoll(s, &pos);
    if (pos != s.size() || v < 1) return false;
    out = v;
    return true;
  } catch (...) {
    return false;
  }
}

bool parseStrictInt(const std::string& s, long long& out) {
  if (s.empty()) return false;
  size_t i = (s[0] == '-' || s[0] == '+') ? 1 : 0;
  if (i >= s.size()) return false;
  for (size_t k = i; k < s.size(); k++) if (!std::isdigit((unsigned char)s[k])) return false;
  try {
    size_t pos = 0;
    long long v = std::stoll(s, &pos);
    if (pos != s.size()) return false;
    out = v;
    return true;
  } catch (...) {
    return false;
  }
}

bool parseStrictNum(const std::string& s, double& out) {
  if (s.empty()) return false;
  char* end = nullptr;
  double v = std::strtod(s.c_str(), &end);
  if (!end || *end != '\0' || !std::isfinite(v)) return false;
  out = v;
  return true;
}

std::vector<std::string> splitCsv(const std::string& s) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == ',') {
      if (!cur.empty()) out.push_back(cur);
      cur.clear();
    } else if (!std::isspace((unsigned char)c)) {
      cur.push_back(c);
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

std::string jsonAsString(const Json* j) {
  if (!j || j->isNull()) return "";
  if (j->kind == Json::Str) return j->s;
  if (j->kind == Json::Bool) return j->b ? "true" : "false";
  if (j->kind == Json::Num) {
    if (std::floor(j->n) == j->n && std::fabs(j->n) < 1e15) return std::to_string((long long)j->n);
    std::ostringstream os; os << j->n; return os.str();
  }
  return j->dump();
}

std::string queryGet(const Json* q, const std::string& k, bool& found) {
  if (!q || q->kind != Json::Obj) { found = false; return ""; }
  const Json* v = q->find(k);
  if (!v || v->isNull()) { found = false; return ""; }
  found = true;
  return jsonAsString(v);
}

void addErr(Json& details, const std::string& field, const std::string& msg) {
  Json d = Json::obj();
  d.set("field", Json::str(field));
  d.set("message", Json::str(msg));
  details.push(std::move(d));
}

Json respWrap(int status, Json body) {
  Json w = Json::obj();
  w.set("status", Json::num(status));
  w.set("body", std::move(body));
  return w;
}

Json failResp(int status, const std::string& code, const std::string& msg, Json details = Json()) {
  Json e = Json::obj(), w = Json::obj();
  e.set("code", Json::str(code));
  e.set("message", Json::str(msg));
  if (details.kind == Json::Arr) e.set("details", std::move(details));
  w.set("error", std::move(e));
  return respWrap(status, std::move(w));
}

Val toVal(const Json& j) {
  switch (j.kind) {
    case Json::Num: return Val::num(j.n);
    case Json::Str: return Val::str(j.s);
    case Json::Bool: return Val::boolean(j.b);
    default: return Val::null();
  }
}

Json valToJson(const Val& v) {
  switch (v.k) {
    case Val::Num: return Json::num(v.n);
    case Val::Str: return Json::str(v.s);
    case Val::Bool: return Json::boolean(v.b);
    default: return Json::null();
  }
}

Json valToJsonForField(const Field& f, const Val& v) {
  if (v.k == Val::Null) return Json::null();
  if (f.type == Type::Int && v.k == Val::Num) return Json::num(std::trunc(v.n));
  return valToJson(v);
}

bool jsonEq(const Json* a, const Json* b) {
  if (!a || !b) return false;
  if (a->isNull() && b->isNull()) return true;
  if (a->kind != b->kind) return false;
  switch (a->kind) {
    case Json::Num: return a->n == b->n;
    case Json::Str: return a->s == b->s;
    case Json::Bool: return a->b == b->b;
    default: return a->dump() == b->dump();
  }
}

int jsonValCmp(const Json* a, const Json* b) {
  bool an = !a || a->isNull(), bn = !b || b->isNull();
  if (an && bn) return 0;
  if (an) return -1;
  if (bn) return 1;
  if (a->kind == Json::Num && b->kind == Json::Num) return a->n < b->n ? -1 : a->n > b->n ? 1 : 0;
  if (a->kind == Json::Bool && b->kind == Json::Bool) return (int)a->b - (int)b->b;
  std::string sa = jsonAsString(a), sb = jsonAsString(b);
  return sa < sb ? -1 : sa > sb ? 1 : 0;
}

bool jsonMatchesFilter(const Field& f, const Json* v, const std::string& op, const std::string& raw, std::string& err) {
  if (op == "=") {
    if (raw == "null") return !v || v->isNull();
    if (!v || v->isNull()) return false;
    if (f.type == Type::Int || f.type == Type::Ref) {
      long long n = 0; if (!parseStrictInt(raw, n)) { err = "se esperaba un entero para '" + f.name + "'"; return false; }
      return v->kind == Json::Num && v->n == (double)n;
    }
    if (f.type == Type::Decimal) {
      double d = 0; if (!parseStrictNum(raw, d)) { err = "se esperaba un número para '" + f.name + "'"; return false; }
      return v->kind == Json::Num && v->n == d;
    }
    if (f.type == Type::Bool) {
      if (raw != "true" && raw != "false") { err = "se esperaba true o false para '" + f.name + "'"; return false; }
      return v->kind == Json::Bool && v->b == (raw == "true");
    }
    return v->kind == Json::Str && v->s == raw;
  }
  if (!v || v->isNull()) return false;
  if (f.type == Type::Int || f.type == Type::Decimal || f.type == Type::Ref) {
    double d = 0; if (!parseStrictNum(raw, d)) { err = "se esperaba un número para '" + f.name + "'"; return false; }
    if (v->kind != Json::Num) return false;
    return op == ">=" ? v->n >= d : v->n <= d;
  }
  if (f.type == Type::Date) {
    if (!validDate(raw)) { err = "debe ser fecha AAAA-MM-DD"; return false; }
    return v->kind == Json::Str && (op == ">=" ? v->s >= raw : v->s <= raw);
  }
  if (f.type == Type::DateTime) {
    if (!validDateTime(raw)) { err = "debe ser fecha y hora AAAA-MM-DDTHH:MM"; return false; }
    return v->kind == Json::Str && (op == ">=" ? v->s >= raw : v->s <= raw);
  }
  return v->kind == Json::Str && (op == ">=" ? v->s >= raw : v->s <= raw);
}

enum class Perm { None, Own, All };

struct SimState {
  bool ready = false;
  App app;
  std::map<std::string, std::vector<Json>> tables;
  std::map<std::string, long long> nextId;
  std::vector<Json> audit;
  long long auditId = 1;

  void logAudit(const std::string& actor, const std::string& role, const std::string& action,
                const std::string& resource, long long recordId, const std::string& detail) {
    Json a = Json::obj();
    a.set("id", Json::num((double)auditId++));
    a.set("ts", Json::str(isoNow()));
    a.set("actor", Json::str(actor));
    a.set("role", Json::str(role));
    a.set("ip", Json::str("wasm-playground"));
    a.set("action", Json::str(action));
    a.set("resource", Json::str(resource));
    a.set("record_id", recordId > 0 ? Json::num((double)recordId) : Json::null());
    a.set("detail", Json::str(detail));
    audit.push_back(std::move(a));
  }

  bool authRequired() const { return !app.roles.empty(); }

  Perm accessLevel(const std::string& role, const Model& m, const std::string& action) const {
    if (!authRequired() || role == "admin") return Perm::All;
    if (!m.access.declared) return Perm::All;
    auto it = m.access.actions.find(action);
    if (it != m.access.actions.end()) {
      for (const auto& r : it->second) if (r.name == "any" || r.name == role) return Perm::All;
    }
    auto oit = m.access.ownActions.find(action);
    if (oit != m.access.ownActions.end()) {
      for (const auto& r : oit->second) if (r.name == role) return Perm::Own;
    }
    return Perm::None;
  }

  bool canEnter(const std::string& role, const Model& m, const std::string& state) const {
    if (!authRequired() || role == "admin") return true;
    auto it = m.access.enter.find(state);
    if (it == m.access.enter.end()) return true;
    for (const auto& r : it->second) if (r.name == "any" || r.name == role) return true;
    return false;
  }

  bool isOwner(const Model& m, const Json& row, const std::string& user) const {
    if (m.ownerField.empty()) return true;
    const Json* v = row.find(m.ownerField);
    return v && v->kind == Json::Str && v->s == user;
  }

  Json* findRowMut(const Model& m, long long id) {
    auto it = tables.find(m.name);
    if (it == tables.end()) return nullptr;
    for (auto& r : it->second) {
      const Json* rid = r.find("id");
      if (rid && rid->kind == Json::Num && (long long)rid->n == id) return &r;
    }
    return nullptr;
  }

  const Json* findRow(const Model& m, long long id) const {
    auto it = tables.find(m.name);
    if (it == tables.end()) return nullptr;
    for (const auto& r : it->second) {
      const Json* rid = r.find("id");
      if (rid && rid->kind == Json::Num && (long long)rid->n == id) return &r;
    }
    return nullptr;
  }

  double childAgg(const Model& cm, const std::string& refCol, long long parentId, const std::string& sumCol) const {
    auto it = tables.find(cm.name);
    if (it == tables.end() || parentId <= 0) return 0;
    double acc = 0;
    for (const auto& r : it->second) {
      const Json* rv = r.find(refCol);
      if (!rv || rv->kind != Json::Num || (long long)rv->n != parentId) continue;
      if (sumCol.empty()) {
        acc += 1;
      } else {
        const Json* sv = r.find(sumCol);
        if (sv && sv->kind == Json::Num) acc += sv->n;
      }
    }
    return acc;
  }

  CallEnv makeCallEnv(const Model& m, long long id) const {
    return [this, &m, id](const std::string& fn, const std::vector<std::string>& args) -> Val {
      if (fn != "child_count" && fn != "child_sum") return Val::null();
      if (args.empty()) return Val::null();
      bool isSum = (fn == "child_sum");
      const Model* cm = app.findModel(args[0]);
      if (!cm) return Val::num(0);
      std::string sumCol = isSum && args.size() > 1 ? args[1] : "";
      size_t refIdx = isSum ? 2 : 1;
      std::string refCol;
      if (args.size() > refIdx) {
        refCol = args[refIdx];
      } else {
        for (const auto& cf : cm->fields) {
          if (!cf.computed && cf.type == Type::Ref && cf.refModel == m.name) { refCol = cf.name; break; }
        }
      }
      if (refCol.empty() || id <= 0) return Val::num(0);
      return Val::num(childAgg(*cm, refCol, id, sumCol));
    };
  }

  Json withComputed(const Model& m, const Json& raw, const CallEnv& callEnv) const {
    Json out = raw;
    std::map<std::string, Val> env;
    for (const auto& kv : raw.o) env[kv.first] = toVal(kv.second);
    Env lookup = [&](const std::string& n) {
      auto it = env.find(n);
      return it == env.end() ? Val::null() : it->second;
    };
    for (const auto& f : m.fields) {
      if (!f.computed) continue;
      Val v = evalExpr(*f.expr, lookup, callEnv);
      env[f.name] = v;
      out.set(f.name, valToJsonForField(f, v));
    }
    return out;
  }

  Json withComputedRow(const Model& m, const Json& raw) const {
    long long id = 0;
    if (const Json* iv = raw.find("id"); iv && iv->kind == Json::Num) id = (long long)iv->n;
    return withComputed(m, raw, makeCallEnv(m, id));
  }

  bool validateAndMerge(const Model& m, const Json& body, const Json* base, Json& merged, Json& details) const {
    if (body.kind != Json::Obj) { addErr(details, "", "el cuerpo debe ser un objeto JSON"); return false; }
    merged = base ? *base : Json::obj();
    for (const auto& kv : body.o) {
      if (kv.first == "id") continue;
      const Field* f = m.find(kv.first);
      if (!f) { addErr(details, kv.first, "campo desconocido '" + kv.first + "'"); continue; }
      if (f->computed) continue;
      const Json& v = kv.second;
      if (v.isNull()) {
        if (f->required && !f->owner) addErr(details, f->name, "el campo '" + f->name + "' es obligatorio");
        else merged.set(f->name, Json::null());
        continue;
      }
      switch (f->type) {
        case Type::Int: {
          if (v.kind != Json::Num || std::floor(v.n) != v.n) { addErr(details, f->name, "debe ser un número entero"); break; }
          if (f->min && v.n < *f->min) addErr(details, f->name, "debe ser >= " + std::to_string(*f->min));
          if (f->max && v.n > *f->max) addErr(details, f->name, "debe ser <= " + std::to_string(*f->max));
          merged.set(f->name, Json::num(v.n));
          break;
        }
        case Type::Decimal: {
          if (v.kind != Json::Num || !std::isfinite(v.n)) { addErr(details, f->name, "debe ser un número"); break; }
          if (f->min && v.n < *f->min) addErr(details, f->name, "debe ser >= " + std::to_string(*f->min));
          if (f->max && v.n > *f->max) addErr(details, f->name, "debe ser <= " + std::to_string(*f->max));
          merged.set(f->name, Json::num(v.n));
          break;
        }
        case Type::Bool: {
          if (v.kind != Json::Bool) { addErr(details, f->name, "debe ser booleano (true/false)"); break; }
          merged.set(f->name, Json::boolean(v.b));
          break;
        }
        case Type::Text: {
          if (v.kind != Json::Str) { addErr(details, f->name, "debe ser texto"); break; }
          size_t cl = detail::charCount(v.s);
          if (f->minlen && (long)cl < *f->minlen) addErr(details, f->name, "debe tener al menos " + std::to_string(*f->minlen) + " caracteres");
          if (f->maxlen && (long)cl > *f->maxlen) addErr(details, f->name, "debe tener como máximo " + std::to_string(*f->maxlen) + " caracteres");
          if (f->required && v.s.empty()) addErr(details, f->name, "el campo '" + f->name + "' es obligatorio");
          merged.set(f->name, Json::str(v.s));
          break;
        }
        case Type::Date: {
          if (v.kind != Json::Str || !validDate(v.s)) { addErr(details, f->name, "debe ser una fecha válida (AAAA-MM-DD)"); break; }
          merged.set(f->name, Json::str(v.s));
          break;
        }
        case Type::DateTime: {
          if (v.kind != Json::Str || !validDateTime(v.s)) { addErr(details, f->name, "debe ser fecha y hora válida (AAAA-MM-DDTHH:MM)"); break; }
          merged.set(f->name, Json::str(v.s));
          break;
        }
        case Type::Enum: {
          if (v.kind != Json::Str || std::find(f->enumValues.begin(), f->enumValues.end(), v.s) == f->enumValues.end()) {
            addErr(details, f->name, "valor no permitido para '" + f->name + "'");
            break;
          }
          merged.set(f->name, Json::str(v.s));
          break;
        }
        case Type::Ref: {
          if (v.kind != Json::Num || std::floor(v.n) != v.n || v.n < 1) { addErr(details, f->name, "debe ser un id entero positivo"); break; }
          const Model* target = app.findModel(f->refModel);
          if (!target || !findRow(*target, (long long)v.n)) {
            addErr(details, f->name, "no existe " + f->refModel + " con id " + std::to_string((long long)v.n));
            break;
          }
          merged.set(f->name, Json::num(v.n));
          break;
        }
      }
    }
    if (!base) {
      for (const auto& f : m.fields) {
        if (f.computed) continue;
        if (!merged.find(f.name)) {
          if (f.defval) {
            if (f.type == Type::Int || f.type == Type::Decimal) {
              double dv = 0; parseStrictNum(*f.defval, dv);
              merged.set(f.name, Json::num(dv));
            } else if (f.type == Type::Bool) {
              merged.set(f.name, Json::boolean(*f.defval == "true"));
            } else {
              merged.set(f.name, Json::str(*f.defval));
            }
          } else if (f.required) {
            addErr(details, f.name, "el campo '" + f.name + "' es obligatorio");
          } else {
            merged.set(f.name, Json::null());
          }
        }
      }
    }
    return details.a.empty();
  }

  bool applyFlows(const Model& m, const Json* base, Json& merged, Json& details,
                  std::vector<std::string>& entered, const CallEnv& callEnv) const {
    for (const auto& fl : m.flows) {
      const Field* f = m.find(fl.field);
      const Json* np = merged.find(fl.field);
      const Json* old = base ? base->find(fl.field) : nullptr;
      std::string entering, fromState;
      if (!base) {
        if (!np || np->isNull()) { addErr(details, f->name, "el estado no puede quedar vacío; al crear debe ser '" + fl.initial + "'"); continue; }
        if (np->s != fl.initial) { addErr(details, f->name, "al crear, el estado inicial debe ser '" + fl.initial + "' (no '" + np->s + "')"); continue; }
        entering = fl.initial;
      } else if (np && (!old || !jsonEq(np, old))) {
        if (np->isNull()) { addErr(details, f->name, "el estado no puede quedar vacío"); continue; }
        fromState = (old && old->kind == Json::Str) ? old->s : "";
        const auto* allowed = fl.from(fromState);
        if (!allowed || std::find(allowed->begin(), allowed->end(), np->s) == allowed->end()) {
          addErr(details, f->name, "no se puede pasar de '" + fromState + "' a '" + np->s + "'");
          continue;
        }
        entering = np->s;
        entered.push_back(entering);
      }
      if (entering.empty()) continue;
      // Ejecutar acciones `on <estado> set campo = expr`
      for (const auto& a : fl.actions) {
        if (a.state != entering) continue;
        Json rec = withComputed(m, merged, callEnv);
        std::map<std::string, Val> env;
        for (const auto& kv : rec.o) env[kv.first] = toVal(kv.second);
        Val v = evalExpr(*a.expr, [&](const std::string& n) { auto it = env.find(n); return it == env.end() ? Val::null() : it->second; }, callEnv);
        const Field* tf = m.find(a.target);
        if (tf) merged.set(a.target, valToJsonForField(*tf, v));
      }
      // Evaluar condiciones `on [from ->] <estado> require cond`
      if (!fl.guards.empty()) {
        Json rec = withComputed(m, merged, callEnv);
        std::map<std::string, Val> env;
        for (const auto& kv : rec.o) env[kv.first] = toVal(kv.second);
        Env lookup = [&](const std::string& n) { auto it = env.find(n); return it == env.end() ? Val::null() : it->second; };
        for (const auto& g : fl.guards) {
          if (g.state != entering) continue;
          if (!g.from.empty() && g.from != fromState) continue;
          Val v = evalExpr(*g.expr, lookup, callEnv);
          if (!(v.k == Val::Bool && v.b)) {
            addErr(details, f->name, g.message.empty() ? ("no se cumple la condición para pasar a '" + entering + "': " + g.src) : g.message);
          }
        }
      }
    }
    return details.a.empty();
  }

  bool runChecks(const Model& m, const Json& merged, Json& details, const CallEnv& callEnv) const {
    if (m.checks.empty()) return true;
    Json rec = withComputed(m, merged, callEnv);
    std::map<std::string, Val> env;
    for (const auto& kv : rec.o) env[kv.first] = toVal(kv.second);
    Env lookup = [&](const std::string& n) { auto it = env.find(n); return it == env.end() ? Val::null() : it->second; };
    for (const auto& c : m.checks) {
      Val v = evalExpr(*c.expr, lookup, callEnv);
      if (v.k == Val::Bool && !v.b) {
        addErr(details, c.field, c.message.empty() ? ("no se cumple la regla: " + c.src) : c.message);
      }
    }
    return details.a.empty();
  }

  bool checkUnique(const Model& m, const Json& cand, long long excludeId, std::string& fieldOut, std::string& msgOut) const {
    auto it = tables.find(m.name);
    if (it == tables.end()) return true;
    for (const auto& row : it->second) {
      const Json* rid = row.find("id");
      if (rid && rid->kind == Json::Num && (long long)rid->n == excludeId) continue;
      for (const auto& f : m.fields) {
        if (f.computed || !f.unique) continue;
        const Json* a = cand.find(f.name), *b = row.find(f.name);
        if (a && !a->isNull() && b && !b->isNull() && jsonEq(a, b)) {
          fieldOut = f.name;
          msgOut = "ya existe un registro con " + f.name + " = '" + jsonAsString(a) + "'";
          return false;
        }
      }
      for (const auto& u : m.uniques) {
        bool allNonNull = true, allEq = true;
        for (const auto& fn : u.fields) {
          const Json* a = cand.find(fn), *b = row.find(fn);
          if (!a || a->isNull() || !b || b->isNull()) { allNonNull = false; break; }
          if (!jsonEq(a, b)) { allEq = false; break; }
        }
        if (allNonNull && allEq) {
          fieldOut = u.fields[0];
          std::string cols;
          for (const auto& fn : u.fields) cols += (cols.empty() ? "" : ", ") + fn;
          msgOut = "ya existe un registro con la misma combinación (" + cols + ")";
          return false;
        }
      }
    }
    return true;
  }

  static bool isIgnored(const std::string& ignoreField, const std::vector<std::string>& ignoreValues, const Json& row) {
    if (ignoreField.empty()) return false;
    const Json* v = row.find(ignoreField);
    if (!v || v->isNull()) return false;
    std::string sv = jsonAsString(v);
    return std::find(ignoreValues.begin(), ignoreValues.end(), sv) != ignoreValues.end();
  }

  bool checkOverlaps(const Model& m, const Json& cand, long long excludeId, std::string& fieldOut, std::string& msgOut) const {
    auto it = tables.find(m.name);
    if (it == tables.end()) return true;
    for (const auto& o : m.overlaps) {
      if (isIgnored(o.ignoreField, o.ignoreValues, cand)) continue;
      const Json* cs = cand.find(o.start), *ce = cand.find(o.end);
      if (!cs || cs->isNull() || !ce || ce->isNull()) continue;
      for (const auto& row : it->second) {
        const Json* rid = row.find("id");
        if (rid && rid->kind == Json::Num && (long long)rid->n == excludeId) continue;
        if (isIgnored(o.ignoreField, o.ignoreValues, row)) continue;
        bool sameGroup = true;
        for (const auto& pf : o.per) {
          const Json* a = cand.find(pf), *b = row.find(pf);
          if (!a || a->isNull() || !b || b->isNull() || !jsonEq(a, b)) { sameGroup = false; break; }
        }
        if (!sameGroup) continue;
        const Json* rs = row.find(o.start), *re = row.find(o.end);
        if (!rs || rs->isNull() || !re || re->isNull()) continue;
        if (jsonValCmp(cs, re) < 0 && jsonValCmp(rs, ce) < 0) {
          fieldOut = o.start;
          long long oid = rid ? (long long)rid->n : 0;
          msgOut = o.message.empty() ? ("el rango " + o.start + "–" + o.end + " se solapa con el registro " + std::to_string(oid)) : o.message;
          return false;
        }
      }
    }
    return true;
  }

  bool checkMaxRules(const Model& m, const Json& cand, long long excludeId, std::string& fieldOut, std::string& msgOut) const {
    auto it = tables.find(m.name);
    for (const auto& mr : m.maxRules) {
      if (isIgnored(mr.ignoreField, mr.ignoreValues, cand)) continue;
      double curVal = 0;
      if (mr.isSum) {
        const Json* cv = cand.find(mr.field);
        if (!cv || cv->isNull()) continue;
        curVal = cv->n;
      }
      bool skipNullPer = false;
      for (const auto& pf : mr.per) {
        const Json* pv = cand.find(pf);
        if (!pv || pv->isNull()) { skipNullPer = true; break; }
      }
      if (skipNullPer) continue;
      long long cnt = 0;
      double sum = 0;
      if (it != tables.end()) {
        for (const auto& row : it->second) {
          const Json* rid = row.find("id");
          if (rid && rid->kind == Json::Num && (long long)rid->n == excludeId) continue;
          if (isIgnored(mr.ignoreField, mr.ignoreValues, row)) continue;
          bool sameGroup = true;
          for (const auto& pf : mr.per) {
            if (!jsonEq(cand.find(pf), row.find(pf))) { sameGroup = false; break; }
          }
          if (!sameGroup) continue;
          cnt++;
          if (mr.isSum) {
            const Json* rv = row.find(mr.field);
            if (rv && rv->kind == Json::Num) sum += rv->n;
          }
        }
      }
      if (mr.isSum) {
        if (sum + curVal > mr.maxSum + 1e-9) {
          fieldOut = mr.field;
          msgOut = mr.message.empty() ? ("la suma de '" + mr.field + "' supera el máximo permitido (" + dpx::detail::fmtNum(mr.maxSum) + ")") : mr.message;
          return false;
        }
      } else {
        if (cnt + 1 > mr.maxCount) {
          fieldOut = mr.per.empty() ? "" : mr.per[0];
          msgOut = mr.message.empty() ? ("se supera el máximo permitido de " + std::to_string(mr.maxCount) + " registros") : mr.message;
          return false;
        }
      }
    }
    return true;
  }

  // Comprueba `on_delete restrict` de forma recursiva antes de borrar nada.
  bool canDeleteRecursive(const Model& m, long long id, std::set<std::pair<std::string, long long>>& visiting,
                          std::string& blockerMsg) const {
    if (!visiting.insert({m.name, id}).second) return true;
    for (const auto& cm : app.models) {
      auto cit = tables.find(cm.name);
      if (cit == tables.end()) continue;
      for (const auto& cf : cm.fields) {
        if (cf.computed || cf.type != Type::Ref || cf.refModel != m.name) continue;
        for (const auto& crow : cit->second) {
          const Json* rv = crow.find(cf.name);
          if (!rv || rv->kind != Json::Num || (long long)rv->n != id) continue;
          long long cid = (long long)crow.find("id")->n;
          if (cf.onDelete == OnDelete::Restrict) {
            blockerMsg = "no se puede borrar: existen registros en '" + cm.route + "' que dependen de este " + m.name;
            return false;
          }
          if (cf.onDelete == OnDelete::Cascade) {
            if (!canDeleteRecursive(cm, cid, visiting, blockerMsg)) return false;
          }
        }
      }
    }
    return true;
  }

  void applyDeleteRecursive(const Model& m, long long id, std::set<std::pair<std::string, long long>>& deleted) {
    if (!deleted.insert({m.name, id}).second) return;
    // Primero cascada / set_null en modelos hijos
    for (const auto& cm : app.models) {
      for (const auto& cf : cm.fields) {
        if (cf.computed || cf.type != Type::Ref || cf.refModel != m.name) continue;
        std::vector<long long> toCascade;
        auto& rows = tables[cm.name];
        for (auto& crow : rows) {
          const Json* rv = crow.find(cf.name);
          if (!rv || rv->kind != Json::Num || (long long)rv->n != id) continue;
          if (cf.onDelete == OnDelete::Cascade) toCascade.push_back((long long)crow.find("id")->n);
          else if (cf.onDelete == OnDelete::SetNull) crow.set(cf.name, Json::null());
        }
        for (long long cid : toCascade) applyDeleteRecursive(cm, cid, deleted);
      }
    }
    auto& selfRows = tables[m.name];
    selfRows.erase(std::remove_if(selfRows.begin(), selfRows.end(), [id](const Json& r) {
      const Json* iv = r.find("id");
      return iv && iv->kind == Json::Num && (long long)iv->n == id;
    }), selfRows.end());
  }

  Json listRows(const Model& m, const Json* q, const std::vector<std::pair<const Field*, std::pair<std::string, std::string>>>& extraFilters, bool unpaged = false) const {
    // Parsear filtros de query
    std::vector<std::pair<const Field*, std::pair<std::string, std::string>>> filters = extraFilters;
    std::string search, orderField = "id";
    bool desc = true;
    long long limit = 20, offset = 0;
    if (q && q->kind == Json::Obj) {
      for (const auto& kv : q->o) {
        std::string val = jsonAsString(&kv.second);
        if (kv.first == "search") { search = lowerStr(val); continue; }
        if (kv.first == "order") {
          if (!val.empty() && val[0] == '-') { desc = true; orderField = val.substr(1); }
          else { desc = false; orderField = val; }
          continue;
        }
        if (kv.first == "limit") {
          long long n = 0;
          if (!parseStrictInt(val, n) || n < 1) return failResp(400, "invalid_param", "limit debe ser >= 1");
          limit = std::min<long long>(n, 500);
          continue;
        }
        if (kv.first == "offset") {
          long long n = 0;
          if (!parseStrictInt(val, n) || n < 0) return failResp(400, "invalid_param", "offset debe ser >= 0");
          offset = n;
          continue;
        }
        if (kv.first == "via" || kv.first == "format") continue;
        std::string fname = kv.first, op = "=";
        if (fname.size() > 4 && fname.substr(fname.size() - 4) == "_gte") { fname = fname.substr(0, fname.size() - 4); op = ">="; }
        else if (fname.size() > 4 && fname.substr(fname.size() - 4) == "_lte") { fname = fname.substr(0, fname.size() - 4); op = "<="; }
        const Field* f = m.find(fname);
        if (!f) return failResp(400, "invalid_param", "campo de filtro desconocido '" + fname + "'");
        filters.push_back({f, {op, val}});
      }
    }
    if (orderField != "id" && !m.find(orderField)) {
      return failResp(400, "invalid_param", "campo de orden desconocido '" + orderField + "'");
    }

    std::vector<Json> matched;
    auto it = tables.find(m.name);
    if (it != tables.end()) {
      for (const auto& raw : it->second) {
        Json row = withComputedRow(m, raw);
        bool ok = true;
        for (const auto& flt : filters) {
          std::string err;
          if (!jsonMatchesFilter(*flt.first, row.find(flt.first->name), flt.second.first, flt.second.second, err)) {
            if (!err.empty()) return failResp(400, "invalid_param", err);
            ok = false; break;
          }
        }
        if (!ok) continue;
        if (!search.empty()) {
          bool hit = false;
          for (const auto& kv : row.o) {
            if (lowerStr(jsonAsString(&kv.second)).find(search) != std::string::npos) { hit = true; break; }
          }
          if (!hit) continue;
        }
        matched.push_back(std::move(row));
      }
    }

    std::sort(matched.begin(), matched.end(), [&](const Json& a, const Json& b) {
      int c = jsonValCmp(a.find(orderField), b.find(orderField));
      if (c == 0) c = jsonValCmp(a.find("id"), b.find("id"));
      return desc ? (c > 0) : (c < 0);
    });

    long long total = (long long)matched.size();
    long long start = unpaged ? 0 : std::min<long long>(offset, total);
    long long end = unpaged ? total : std::min<long long>(total, start + limit);
    Json data = Json::arr();
    for (long long i = start; i < end; i++) data.push(std::move(matched[(size_t)i]));
    Json page = Json::obj();
    page.set("data", std::move(data));
    page.set("total", Json::num((double)total));
    page.set("limit", Json::num((double)(unpaged ? total : limit)));
    page.set("offset", Json::num((double)(unpaged ? 0 : offset)));
    return respWrap(200, std::move(page));
  }

  Json summaryRows(const Model& m, const Json* q, const std::vector<std::pair<const Field*, std::pair<std::string, std::string>>>& extraFilters) const {
    bool found = false;
    std::string groupSpec = queryGet(q, "group", found);
    std::string groupFieldName, groupBy;
    const Field* gf = nullptr;
    if (!groupSpec.empty()) {
      size_t col = groupSpec.find(':');
      if (col != std::string::npos) {
        groupFieldName = groupSpec.substr(0, col);
        groupBy = groupSpec.substr(col + 1);
      } else {
        groupFieldName = groupSpec;
      }
      gf = m.find(groupFieldName);
      if (!gf) return failResp(400, "invalid_param", "no se puede agrupar por '" + groupFieldName + "': ese campo no existe");
      if (!groupBy.empty()) {
        if (gf->type != Type::Date && gf->type != Type::DateTime)
          return failResp(400, "invalid_param", "solo se puede agrupar por día, mes o año un campo date o datetime ('" + groupFieldName + "' es " + typeName(gf->type) + ")");
        if (groupBy != "day" && groupBy != "month" && groupBy != "year")
          return failResp(400, "invalid_param", "la agrupación debe ser day, month o year");
      }
    }

    std::vector<std::pair<std::string, const Field*>> metrics;
    std::vector<std::string> metricKeys;
    for (const char* fn : {"sum", "avg", "min", "max"}) {
      bool mf = false;
      std::string raw = queryGet(q, fn, mf);
      if (!mf || raw.empty()) continue;
      bool minmax = std::string(fn) == "min" || std::string(fn) == "max";
      for (const auto& name : splitCsv(raw)) {
        if (name.empty()) continue;
        const Field* fld = m.find(name);
        if (!fld) return failResp(400, "invalid_param", std::string(fn) + ": el campo '" + name + "' no existe");
        bool numeric = fld->type == Type::Int || fld->type == Type::Decimal;
        bool ordered = numeric || fld->type == Type::Date || fld->type == Type::DateTime;
        if (!(minmax ? ordered : numeric))
          return failResp(400, "invalid_param", std::string(fn) + " necesita un campo " + (minmax ? "numérico o de fecha" : "numérico (int o decimal)") + ", pero '" + name + "' es " + typeName(fld->type));
        metrics.push_back({fn, fld});
        metricKeys.push_back(std::string(fn) + "_" + name);
        if (metrics.size() > 10) return failResp(400, "invalid_param", "como máximo 10 métricas por resumen");
      }
    }

    std::string orderRaw = queryGet(q, "order", found);
    bool desc = true;
    std::string orderKey = "count";
    if (!orderRaw.empty()) {
      if (orderRaw[0] == '-') { desc = true; orderKey = orderRaw.substr(1); }
      else { desc = false; orderKey = orderRaw; }
      bool known = orderKey == "group" || orderKey == "count" ||
                   std::find(metricKeys.begin(), metricKeys.end(), orderKey) != metricKeys.end();
      if (!known)
        return failResp(400, "invalid_param", "no se puede ordenar por '" + orderKey + "': usa group, count o una de las métricas pedidas (p. ej. sum_total)");
    }
    long long limit = 50;
    std::string limRaw = queryGet(q, "limit", found);
    if (found && (!parseStrictInt(limRaw, limit) || limit < 1))
      return failResp(400, "invalid_param", "limit debe ser un entero ≥ 1");
    if (limit > 1000) limit = 1000;

    // Reutilizar listRows sin paginación (copia sin order/group/sum/avg/min/max/limit/offset)
    Json listQ = Json::obj();
    if (q && q->kind == Json::Obj) {
      for (const auto& kv : q->o) {
        const auto& k = kv.first;
        if (k == "group" || k == "sum" || k == "avg" || k == "min" || k == "max" || k == "order" || k == "limit" || k == "offset") continue;
        listQ.set(k, kv.second);
      }
    }
    Json listed = listRows(m, &listQ, extraFilters, true);
    if (listed.find("status")->n != 200) return listed;
    const auto& rows = listed.find("body")->find("data")->a;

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
      if (!groupBy.empty() && v->kind == Json::Str) {
        size_t len = groupBy == "day" ? 10 : groupBy == "month" ? 7 : 4;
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

    std::map<GroupKey, Bucket> groups;
    Bucket tot;
    tot.acc.resize(metrics.size());
    for (const auto& r : rows) {
      tot.count++;
      for (size_t i = 0; i < metrics.size(); i++) tot.acc[i].add(r.find(metrics[i].second->name));
      if (gf) {
        GroupKey gk = toGroupKey(r.find(gf->name));
        auto& bk = groups[gk];
        if (bk.acc.empty() && !metrics.empty()) bk.acc.resize(metrics.size());
        bk.count++;
        for (size_t i = 0; i < metrics.size(); i++) bk.acc[i].add(r.find(metrics[i].second->name));
      }
    }

    Json total = Json::obj();
    total.set("count", Json::num((double)tot.count));
    for (size_t i = 0; i < metrics.size(); i++) total.set(metricKeys[i], tot.acc[i].value(metrics[i].first));

    Json outRows = Json::arr();
    if (!gf) {
      outRows.push(total);
    } else {
      std::vector<std::pair<GroupKey, Json>> items;
      items.reserve(groups.size());
      for (auto& kv : groups) {
        Json gr = Json::obj();
        gr.set(gf->name, groupKeyToJson(kv.first));
        gr.set("count", Json::num((double)kv.second.count));
        for (size_t i = 0; i < metrics.size(); i++) gr.set(metricKeys[i], kv.second.acc[i].value(metrics[i].first));
        items.push_back({kv.first, std::move(gr)});
      }
      std::sort(items.begin(), items.end(), [&](const std::pair<GroupKey, Json>& a, const std::pair<GroupKey, Json>& b) {
        int c = 0;
        if (orderKey == "group") {
          c = (a.first < b.first) ? -1 : (b.first < a.first) ? 1 : 0;
        } else {
          c = jsonValCmp(a.second.find(orderKey), b.second.find(orderKey));
        }
        if (c != 0) return desc ? (c > 0) : (c < 0);
        return a.first < b.first;
      });
      for (size_t i = 0; i < items.size() && (long long)i < limit; i++) outRows.push(std::move(items[i].second));
    }

    Json out = Json::obj();
    out.set("group", gf ? Json::str(gf->name) : Json::null());
    out.set("by", groupBy.empty() ? Json::null() : Json::str(groupBy));
    out.set("rows", std::move(outRows));
    out.set("total", std::move(total));
    return respWrap(200, std::move(out));
  }

  Json handle(const Json& req) {
    if (!ready) return failResp(400, "not_ready", "compila un archivo .dpx válido primero");
    bool f = false;
    std::string method = "GET";
    if (const Json* mv = req.find("method"); mv && mv->kind == Json::Str) method = mv->s;
    for (char& c : method) c = (char)std::toupper((unsigned char)c);
    std::string path = "/";
    if (const Json* pv = req.find("path"); pv && pv->kind == Json::Str) path = pv->s;
    std::string user = "demo";
    if (const Json* uv = req.find("user"); uv && uv->kind == Json::Str && !uv->s.empty()) user = uv->s;
    std::string role = authRequired() ? "admin" : "";
    if (const Json* rv = req.find("role"); rv && rv->kind == Json::Str && !rv->s.empty()) role = rv->s;
    const Json* q = req.find("query");
    const Json* bodyPtr = req.find("body");
    Json body = bodyPtr ? *bodyPtr : Json::obj();

    if (path == "/health") {
      Json h = Json::obj(); h.set("status", Json::str("ok")); h.set("version", Json::str(DPX_VERSION));
      return respWrap(200, std::move(h));
    }
    if (path == "/_schema") return respWrap(200, schemaJson(app, 1));
    if (path == "/_me") {
      Json j = Json::obj(), perm = Json::obj();
      j.set("auth", Json::boolean(authRequired()));
      j.set("name", authRequired() ? Json::str(user) : Json::null());
      j.set("role", authRequired() ? Json::str(role) : Json::null());
      j.set("super", Json::boolean(role == "admin"));
      for (const auto& m : app.models) {
        Json c = Json::obj(), deny = Json::arr(), ownOnly = Json::arr();
        for (const char* a : {"read", "create", "update", "delete"}) {
          Perm pm = accessLevel(role, m, a);
          c.set(a, Json::boolean(pm != Perm::None));
          if (pm == Perm::Own) ownOnly.push(Json::str(a));
        }
        for (const auto& fl : m.flows) for (const auto& st : fl.order)
          if (authRequired() && !canEnter(role, m, st)) deny.push(Json::str(st));
        c.set("denyEnter", std::move(deny));
        c.set("ownerField", m.ownerField.empty() ? Json::null() : Json::str(m.ownerField));
        c.set("ownOnly", std::move(ownOnly));
        perm.set(m.route, std::move(c));
      }
      j.set("can", std::move(perm));
      return respWrap(200, std::move(j));
    }
    if (path == "/api/_audit") {
      if (method != "GET") return failResp(405, "method_not_allowed", "método no permitido");
      if (authRequired() && role != "admin")
        return failResp(403, "forbidden", "solo el rol 'admin' puede consultar el registro de auditoría");
      Json data = Json::arr();
      for (auto it = audit.rbegin(); it != audit.rend(); ++it) data.push(*it);
      Json out = Json::obj();
      out.set("data", std::move(data));
      out.set("total", Json::num((double)audit.size()));
      return respWrap(200, std::move(out));
    }

    if (path.rfind("/api/", 0) != 0) return failResp(404, "not_found", "ruta no encontrada: " + path);
    std::string rest = path.substr(5);
    size_t sl = rest.find('/');
    std::string route = rest.substr(0, sl);
    bool hasId = (sl != std::string::npos);
    std::string idPart = hasId ? rest.substr(sl + 1) : "";
    const Model* m = app.findRoute(route);
    if (!m) return failResp(404, "not_found", "no existe el recurso '" + route + "'");

    std::string action = method == "GET" ? "read" : method == "POST" ? "create" : method == "PUT" ? "update" : method == "DELETE" ? "delete" : "";
    if (!action.empty() && accessLevel(role, *m, action) == Perm::None) {
      return failResp(403, "forbidden", "el rol '" + role + "' no tiene permiso '" + action + "' en " + m->route);
    }

    if (!hasId || idPart.empty()) {
      if (method == "GET") {
        std::vector<std::pair<const Field*, std::pair<std::string, std::string>>> extra;
        if (accessLevel(role, *m, "read") == Perm::Own)
          extra.push_back({m->find(m->ownerField), {"=", user}});
        return listRows(*m, q, extra);
      }
      if (method == "POST") {
        if (body.kind != Json::Obj) return failResp(400, "invalid_json", "el cuerpo debe ser un objeto JSON");
        if (!m->ownerField.empty() && authRequired()) {
          const Json* ov = body.find(m->ownerField);
          if (role != "admin") {
            if (ov && !ov->isNull() && (ov->kind != Json::Str || (!ov->s.empty() && ov->s != user))) {
              return failResp(403, "forbidden", "no puedes asignar registros a otro usuario");
            }
            body.set(m->ownerField, Json::str(user));
          } else if (!ov || ov->isNull() || (ov->kind == Json::Str && ov->s.empty())) {
            body.set(m->ownerField, Json::str(user));
          }
        }
        Json merged, details = Json::arr();
        if (!validateAndMerge(*m, body, nullptr, merged, details))
          return failResp(422, "validation", "datos inválidos", std::move(details));
        std::vector<std::string> entered;
        CallEnv callEnv = makeCallEnv(*m, 0);
        if (!applyFlows(*m, nullptr, merged, details, entered, callEnv) || !runChecks(*m, merged, details, callEnv))
          return failResp(422, "validation", "datos inválidos", std::move(details));
        std::string ef, em;
        if (!checkUnique(*m, merged, 0, ef, em)) {
          Json d = Json::arr(); addErr(d, ef, em);
          return failResp(409, "conflict", em, std::move(d));
        }
        if (!checkOverlaps(*m, merged, 0, ef, em) || !checkMaxRules(*m, merged, 0, ef, em)) {
          Json d = Json::arr(); addErr(d, ef, em);
          return failResp(422, "validation", "datos inválidos", std::move(d));
        }
        long long id = nextId[m->name];
        if (id < 1) id = 1;
        nextId[m->name] = id + 1;
        merged.set("id", Json::num((double)id));
        tables[m->name].push_back(merged);
        logAudit(user, role, "create", m->route, id, "");
        return respWrap(201, withComputedRow(*m, merged));
      }
      return failResp(405, "method_not_allowed", "método no permitido");
    }

    if (idPart == "summary") {
      if (method != "GET") return failResp(405, "method_not_allowed", "método no permitido");
      std::vector<std::pair<const Field*, std::pair<std::string, std::string>>> extra;
      if (accessLevel(role, *m, "read") == Perm::Own)
        extra.push_back({m->find(m->ownerField), {"=", user}});
      return summaryRows(*m, q, extra);
    }

    size_t nested = idPart.find('/');
    if (nested != std::string::npos) {
      if (method != "GET") return failResp(405, "method_not_allowed", "método no permitido");
      long long pid = 0;
      if (!parsePositiveId(idPart.substr(0, nested), pid)) return failResp(400, "invalid_id", "el id debe ser un entero positivo");
      std::string childRoute = idPart.substr(nested + 1);
      const Json* parent = findRow(*m, pid);
      if (!parent) return failResp(404, "not_found", m->name + " " + std::to_string(pid) + " no existe");
      if (accessLevel(role, *m, "read") == Perm::Own && !isOwner(*m, *parent, user))
        return failResp(403, "forbidden", "solo puedes ver tus propios registros de " + m->route);
      const Model* cm = app.findRoute(childRoute);
      if (!cm) return failResp(404, "not_found", "no existe el recurso '" + childRoute + "'");
      Perm cPerm = accessLevel(role, *cm, "read");
      if (cPerm == Perm::None) return failResp(403, "forbidden", "sin permiso 'read' en " + cm->route);
      std::vector<const Field*> refs;
      for (const auto& cf : cm->fields) if (!cf.computed && cf.type == Type::Ref && cf.refModel == m->name) refs.push_back(&cf);
      if (refs.empty()) return failResp(404, "not_found", cm->name + " no tiene relación con " + m->name);
      std::string via = queryGet(q, "via", f);
      const Field* viaField = nullptr;
      if (!via.empty()) {
        for (auto* rf : refs) if (rf->name == via) viaField = rf;
        if (!viaField) return failResp(400, "invalid_param", "el campo '" + via + "' no relaciona " + cm->name + " con " + m->name);
      } else if (refs.size() > 1) {
        std::string opts;
        for (auto* rf : refs) opts += (opts.empty() ? "" : ", ") + rf->name;
        return failResp(400, "invalid_param", cm->name + " tiene varias relaciones con " + m->name + "; indica ?via=<campo> (" + opts + ")");
      } else {
        viaField = refs[0];
      }
      std::vector<std::pair<const Field*, std::pair<std::string, std::string>>> extra = {{viaField, {"=", std::to_string(pid)}}};
      if (cPerm == Perm::Own) extra.push_back({cm->find(cm->ownerField), {"=", user}});
      return listRows(*cm, q, extra);
    }

    long long id = 0;
    if (!parsePositiveId(idPart, id)) return failResp(400, "invalid_id", "el id debe ser un entero positivo");
    Json* existing = findRowMut(*m, id);
    if (!existing) return failResp(404, "not_found", m->name + " " + idPart + " no existe");

    if (method == "GET") {
      if (accessLevel(role, *m, "read") == Perm::Own && !isOwner(*m, *existing, user))
        return failResp(403, "forbidden", "solo puedes ver tus propios registros de " + m->route);
      return respWrap(200, withComputedRow(*m, *existing));
    }
    if (method == "PUT") {
      if (accessLevel(role, *m, "update") == Perm::Own && !isOwner(*m, *existing, user))
        return failResp(403, "forbidden", "solo puedes editar tus propios registros de " + m->route);
      if (!m->ownerField.empty() && authRequired() && role != "admin" && body.kind == Json::Obj) {
        if (const Json* ov = body.find(m->ownerField)) {
          if (!jsonEq(ov, existing->find(m->ownerField)))
            return failResp(403, "forbidden", "solo 'admin' puede cambiar el propietario del registro");
        }
      }
      Json merged, details = Json::arr();
      if (!validateAndMerge(*m, body, existing, merged, details))
        return failResp(422, "validation", "datos inválidos", std::move(details));
      std::vector<std::string> entered;
      CallEnv callEnv = makeCallEnv(*m, id);
      if (!applyFlows(*m, existing, merged, details, entered, callEnv))
        return failResp(422, "validation", "datos inválidos", std::move(details));
      for (const auto& st : entered) {
        if (!canEnter(role, *m, st))
          return failResp(403, "forbidden", "el rol '" + role + "' no puede pasar un registro a '" + st + "'");
      }
      if (!runChecks(*m, merged, details, callEnv))
        return failResp(422, "validation", "datos inválidos", std::move(details));
      std::string ef, em;
      if (!checkUnique(*m, merged, id, ef, em)) {
        Json d = Json::arr(); addErr(d, ef, em);
        return failResp(409, "conflict", em, std::move(d));
      }
      if (!checkOverlaps(*m, merged, id, ef, em) || !checkMaxRules(*m, merged, id, ef, em)) {
        Json d = Json::arr(); addErr(d, ef, em);
        return failResp(422, "validation", "datos inválidos", std::move(d));
      }
      *existing = merged;
      logAudit(user, role, entered.empty() ? "update" : "transition", m->route, id, entered.empty() ? "" : ("-> " + entered[0]));
      return respWrap(200, withComputedRow(*m, *existing));
    }
    if (method == "DELETE") {
      if (accessLevel(role, *m, "delete") == Perm::Own && !isOwner(*m, *existing, user))
        return failResp(403, "forbidden", "solo puedes borrar tus propios registros de " + m->route);
      std::set<std::pair<std::string, long long>> visiting;
      std::string blocker;
      if (!canDeleteRecursive(*m, id, visiting, blocker))
        return failResp(409, "conflict", blocker);
      std::set<std::pair<std::string, long long>> deleted;
      applyDeleteRecursive(*m, id, deleted);
      logAudit(user, role, "delete", m->route, id, "");
      return respWrap(204, Json::null());
    }
    return failResp(405, "method_not_allowed", "método no permitido");
  }
};

SimState g_sim;

}  // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE
const char* dpx_wasm_version() {
  return DPX_VERSION;
}

EMSCRIPTEN_KEEPALIVE
const char* dpx_wasm_templates() {
  Json res = Json::obj();
  res.set("version", Json::str(DPX_VERSION));
  res.set("prompt", Json::str(PROMPT_GUIDE));
  Json arr = Json::arr();
  const size_t n = sizeof(TEMPLATES) / sizeof(TEMPLATES[0]);
  for (size_t i = 0; i < n; i++) {
    Json t = Json::obj();
    t.set("name", Json::str(TEMPLATES[i].name));
    t.set("body", Json::str(TEMPLATES[i].body));
    arr.push(std::move(t));
  }
  {
    Json t = Json::obj();
    t.set("name", Json::str("crm_v12"));
    t.set("body", Json::str(CRM_V12_TEMPLATE));
    arr.push(std::move(t));
  }
  res.set("templates", std::move(arr));
  g_out = res.dump();
  return g_out.c_str();
}

EMSCRIPTEN_KEEPALIVE
const char* dpx_wasm_compile(const char* src) {
  std::string input = src ? src : "";
  try {
    App app = parse(input, "playground.dpx");
    Json res = Json::obj();
    res.set("ok", Json::boolean(true));
    res.set("app", Json::str(app.name));
    res.set("version", Json::str(DPX_VERSION));
    res.set("formatted", Json::str(formatDpx(app, input)));
    res.set("schema", schemaJson(app, 1));
    res.set("openapi", Json::parse(openapiJson(app, DPX_VERSION)));
    res.set("ts", Json::str(tsClient(app, DPX_VERSION)));
    g_out = res.dump();
  } catch (const ParseError& e) {
    g_out = makeDiagResult({diagFromParseError(e)}).dump();
  } catch (const std::exception& e) {
    g_out = makeDiagResult({diagFromMsg(e.what())}).dump();
  }
  return g_out.c_str();
}

EMSCRIPTEN_KEEPALIVE
const char* dpx_wasm_sim_reset(const char* src) {
  std::string input = src ? src : "";
  try {
    App app = parse(input, "playground.dpx");
    g_sim = SimState{};
    g_sim.ready = true;
    g_sim.app = std::move(app);
    Json res = Json::obj();
    res.set("ok", Json::boolean(true));
    res.set("app", Json::str(g_sim.app.name));
    Json roles = Json::arr();
    for (const auto& r : g_sim.app.roles) roles.push(Json::str(r));
    roles.push(Json::str("admin"));
    res.set("roles", std::move(roles));
    res.set("schema", schemaJson(g_sim.app, 1));
    g_out = res.dump();
  } catch (const ParseError& e) {
    g_sim.ready = false;
    g_out = makeDiagResult({diagFromParseError(e)}).dump();
  } catch (const std::exception& e) {
    g_sim.ready = false;
    g_out = makeDiagResult({diagFromMsg(e.what())}).dump();
  }
  return g_out.c_str();
}

EMSCRIPTEN_KEEPALIVE
const char* dpx_wasm_sim_request(const char* reqJson) {
  try {
    Json req = Json::parse(reqJson ? reqJson : "{}");
    g_out = g_sim.handle(req).dump();
  } catch (const std::exception& e) {
    g_out = failResp(400, "invalid_json", e.what()).dump();
  }
  return g_out.c_str();
}

}  // extern "C"
