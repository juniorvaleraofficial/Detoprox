// Detoprox — lenguaje .dtp: AST + lexer + parser + validador semántico.
#pragma once
#include <algorithm>
#include <cctype>
#include <functional>
#include <cstdlib>
#include <optional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "expr.hpp"

namespace dpx {

enum class Type { Int, Text, Decimal, Bool, Date, DateTime, Enum, Ref };

inline const char* typeName(Type t) {
  switch (t) {
    case Type::Int: return "int";
    case Type::Text: return "text";
    case Type::Decimal: return "decimal";
    case Type::Bool: return "bool";
    case Type::Date: return "date";
    case Type::DateTime: return "datetime";
    case Type::Enum: return "enum";
    case Type::Ref: return "ref";
  }
  return "?";
}

// Fecha ISO AAAA-MM-DD válida (mes, día y años bisiestos comprobados).
inline bool validDate(const std::string& s) {
  if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
  for (size_t i : {0, 1, 2, 3, 5, 6, 8, 9}) if (s[i] < '0' || s[i] > '9') return false;
  int y = std::atoi(s.substr(0, 4).c_str()), m = std::atoi(s.substr(5, 2).c_str()), d = std::atoi(s.substr(8, 2).c_str());
  if (m < 1 || m > 12 || d < 1) return false;
  static const int dm[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int max = dm[m - 1] + ((m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) ? 1 : 0);
  return d <= max;
}

// Fecha y hora ISO 8601: AAAA-MM-DDTHH:MM[:SS[.fff]][Z|±HH:MM]
inline bool validDateTime(const std::string& s) {
  if (s.size() < 16 || !validDate(s.substr(0, 10)) || s[10] != 'T') return false;
  auto dig = [&](size_t i) { return i < s.size() && s[i] >= '0' && s[i] <= '9'; };
  if (!dig(11) || !dig(12) || s[13] != ':' || !dig(14) || !dig(15)) return false;
  if (std::atoi(s.substr(11, 2).c_str()) > 23 || std::atoi(s.substr(14, 2).c_str()) > 59) return false;
  size_t i = 16;
  if (i < s.size() && s[i] == ':') {
    if (!dig(i + 1) || !dig(i + 2) || std::atoi(s.substr(i + 1, 2).c_str()) > 59) return false;
    i += 3;
    if (i < s.size() && s[i] == '.') {
      i++;
      if (!dig(i)) return false;
      while (dig(i)) i++;
    }
  }
  if (i == s.size()) return true;
  if (s[i] == 'Z') return i + 1 == s.size();
  if ((s[i] == '+' || s[i] == '-') && s.size() == i + 6 && dig(i + 1) && dig(i + 2) && s[i + 3] == ':' && dig(i + 4) && dig(i + 5))
    return std::atoi(s.substr(i + 1, 2).c_str()) <= 23 && std::atoi(s.substr(i + 4, 2).c_str()) <= 59;
  return false;
}

enum class OnDelete { Restrict, Cascade, SetNull };

inline const char* onDeleteName(OnDelete o) {
  switch (o) {
    case OnDelete::Restrict: return "restrict";
    case OnDelete::Cascade: return "cascade";
    case OnDelete::SetNull: return "set_null";
  }
  return "restrict";
}

struct Field {
  std::string name;
  Type type = Type::Text;
  bool required = false;
  bool unique = false;
  std::optional<std::string> defval;  // texto literal ya validado contra el tipo
  std::optional<double> min, max;     // int / decimal
  std::optional<long> minlen, maxlen; // text (en caracteres)
  std::vector<std::string> enumValues; // enum("a","b")
  std::string refModel;                // ref Modelo
  int refLine = 0, refCol = 0;         // posición para errores al resolver la referencia
  OnDelete onDelete = OnDelete::Restrict; // acción al borrar el registro referenciado
  bool owner = false;                  // propietario del registro (text; se asigna automáticamente al usuario actual)
  bool computed = false;               // campo calculado: nombre: tipo = expresión (no se guarda)
  ExprP expr;                          // expresión del campo calculado
  std::string exprSrc;                 // texto original de la expresión
};

// Regla de validación: `check <expresión> [message "texto"]`, a nivel de campo o de modelo.
struct Check {
  ExprP expr;
  std::string message;  // vacío = mensaje por defecto con el texto de la regla
  std::string src;      // texto original de la expresión
  std::string field;    // campo al que se atribuye el error ("" = regla del modelo)
  int line = 0, col = 0;
};

// Flujo de estados sobre un campo enum: transiciones permitidas, acciones automáticas y condiciones.
struct StateRef { std::string name; int line = 0, col = 0; };
struct FlowAction {                    // on <estado> set <campo> = <expr>
  std::string state, target, src;
  ExprP expr;
  int sline = 0, scol = 0, tline = 0, tcol = 0;
};
struct FlowGuard {                     // on [desde ->] <estado> require <expr> [message "..."]
  std::string from;                    // "" = al entrar desde cualquier estado
  std::string state, src, message;
  ExprP expr;
  int fline = 0, fcol = 0, sline = 0, scol = 0;
};
struct Flow {
  std::string field;
  int line = 0, col = 0;                                   // posición de la palabra 'flow'
  int fline = 0, fcol = 0;                                 // posición del nombre del campo
  std::vector<std::string> order;                          // estados en orden de aparición
  std::map<std::string, std::vector<std::string>> next;    // estado -> destinos permitidos
  std::vector<StateRef> refs;                              // cada estado mencionado (para errores)
  std::vector<FlowAction> actions;
  std::vector<FlowGuard> guards;
  std::string initial;                                     // = default del campo (se completa al validar)
  const std::vector<std::string>* from(const std::string& st) const {
    auto it = next.find(st);
    return it == next.end() ? nullptr : &it->second;
  }
};

// Permisos por rol (bloque `access`), unicidad compuesta, rangos sin solape y reglas agregadas.
struct RoleRef { std::string name; int line = 0, col = 0; };
struct Access {
  bool declared = false;
  int line = 0, col = 0;
  std::map<std::string, std::vector<RoleRef>> actions;     // read | create | update | delete -> roles ("any" = cualquier usuario con sesión)
  std::map<std::string, std::vector<RoleRef>> ownActions;  // read | update | delete own -> roles con acceso solo a sus propios registros
  std::map<std::string, StateRef> ownPos;
  std::map<std::string, std::vector<RoleRef>> enter;       // estado -> roles que pueden entrar en él (transiciones)
  std::map<std::string, StateRef> enterPos;
};
struct UniqueSet {                                         // unique (a, b, ...)
  std::vector<std::string> fields;
  std::vector<StateRef> refs;
  int line = 0, col = 0;
};
struct Overlap {                                           // no_overlap inicio, fin [per campo, ...] [ignoring ...] [message "..."]
  std::string start, end, message;
  std::vector<std::string> per;
  std::string ignoreField;                                 // ignoring estado cancelada: esos registros no cuentan ni se ven afectados
  std::vector<std::string> ignoreValues;
  std::vector<StateRef> ignoreRefs;                        // [0] = campo, el resto = valores
  std::vector<StateRef> refs;                              // inicio, fin y los campos de `per`, en orden
  int line = 0, col = 0;
};
struct MaxRule {                                           // max_count N / max_sum campo, N [per ...] [ignoring ...] [message "..."]
  bool isSum = false;
  std::string field;
  StateRef fieldRef;
  long long maxCount = 0;
  double maxSum = 0;
  std::vector<std::string> per;
  std::vector<StateRef> perRefs;
  std::string ignoreField;
  std::vector<std::string> ignoreValues;
  std::vector<StateRef> ignoreRefs;
  std::string message;
  int line = 0, col = 0;
};

struct Model {
  std::string name;
  std::string route;  // p.ej. "productos"  -> /api/productos
  std::string ownerField;
  std::vector<Field> fields;
  std::vector<Check> checks;
  std::vector<Flow> flows;
  Access access;
  std::vector<UniqueSet> uniques;
  std::vector<Overlap> overlaps;
  std::vector<MaxRule> maxRules;
  const Flow* flowOf(const std::string& field) const {
    for (auto& f : flows) if (f.field == field) return &f;
    return nullptr;
  }
  const Field* find(const std::string& n) const {
    for (auto& f : fields) if (f.name == n) return &f;
    return nullptr;
  }
};

struct App {
  std::string name = "App";
  std::string db = "detoprox.db";
  std::vector<std::string> roles;   // `roles a, b, c` (además del rol implícito `admin`)
  std::vector<Model> models;
  const Model* findModel(const std::string& n) const {
    for (auto& m : models) if (m.name == n) return &m;
    return nullptr;
  }
  const Model* findRoute(const std::string& r) const {
    for (auto& m : models) if (m.route == r) return &m;
    return nullptr;
  }
};

struct ParseError : std::runtime_error {
  int line, col;
  std::string msg, file;
  ParseError(const std::string& f, int l, int c, const std::string& m)
      : std::runtime_error(f + ":" + std::to_string(l) + ":" + std::to_string(c) + " — " + m),
        line(l), col(c), msg(m), file(f) {}
};

namespace detail {

enum class Tk { Ident, String, Number, LBrace, RBrace, LParen, RParen, Colon, Comma, Op, End };
struct Token { Tk k; std::string text; int line, col; size_t off = 0, end = 0; };

inline size_t editDistance(const std::string& a, const std::string& b) {
  std::vector<size_t> prev(b.size() + 1), cur(b.size() + 1);
  for (size_t j = 0; j <= b.size(); j++) prev[j] = j;
  for (size_t i = 1; i <= a.size(); i++) {
    cur[0] = i;
    for (size_t j = 1; j <= b.size(); j++) {
      size_t sub = prev[j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1);
      cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, sub});
    }
    std::swap(prev, cur);
  }
  return prev[b.size()];
}

inline std::string suggest(const std::string& w, const std::vector<std::string>& options) {
  std::string best; size_t bd = 3;
  for (auto& o : options) {
    size_t d = editDistance(w, o);
    if (d < bd) { bd = d; best = o; }
  }
  return best.empty() ? "" : " ¿quisiste decir '" + best + "'?";
}

class Parser {
 public:
  Parser(const std::string& src, std::string file) : file_(std::move(file)), src_(src) { lex(src); }

  App parse() {
    App app;
    bool haveApp = false;
    while (peek().k != Tk::End) {
      Token t = expect(Tk::Ident, "'app', 'db', 'roles' o 'model'");
      if (t.text == "app") {
        if (haveApp) fail(t, "'app' ya fue declarado");
        app.name = expect(Tk::Ident, "el nombre de la app").text;
        haveApp = true;
      } else if (t.text == "db") {
        app.db = expect(Tk::String, "una ruta entre comillas, p.ej. db \"datos.db\"").text;
      } else if (t.text == "roles") {
        for (;;) {
          Token r = expect(Tk::Ident, "el nombre de un rol, p.ej. roles vendedor, bodega");
          if (r.text == "admin") fail(r, "'admin' ya existe siempre (puede todo); no hace falta declararlo.");
          if (r.text == "any") fail(r, "'any' es una palabra reservada (significa «cualquier usuario con sesión»).");
          if (std::find(app.roles.begin(), app.roles.end(), r.text) != app.roles.end()) fail(r, "el rol '" + r.text + "' está repetido.");
          app.roles.push_back(r.text);
          if (peek().k == Tk::Comma) { next(); continue; }
          break;
        }
      } else if (t.text == "model") {
        app.models.push_back(parseModel(app));
      } else {
        fail(t, "se esperaba 'app', 'db', 'roles' o 'model' pero encontré '" + t.text + "'." +
                    suggest(t.text, {"app", "db", "roles", "model"}));
      }
    }
    if (app.models.empty()) throw ParseError(file_, 1, 1, "el archivo no declara ningún 'model'.");
    std::vector<std::string> names;
    for (auto& m : app.models) names.push_back(m.name);
    for (auto& m : app.models)
      for (auto& f : m.fields)
        if (f.type == Type::Ref && !app.findModel(f.refModel))
          throw ParseError(file_, f.refLine, f.refCol, "el modelo '" + f.refModel + "' (usado en '" + m.name + "." + f.name + "') no existe." + suggest(f.refModel, names));
    for (auto& m : app.models) {
      validateFlows(m);
      validateModelRules(m);
      typecheckModel(app, m);
    }
    std::vector<std::string> known = app.roles;
    known.push_back("admin");
    known.push_back("any");
    for (auto& m : app.models) {
      auto chk = [&](const std::vector<RoleRef>& rs) {
        for (auto& r : rs) {
          if (std::find(known.begin(), known.end(), r.name) != known.end()) continue;
          throw ParseError(file_, r.line, r.col,
              app.roles.empty() ? "el rol '" + r.name + "' no está declarado: añade al principio del archivo una línea  roles " + r.name
                                : "el rol '" + r.name + "' no está declarado en 'roles'." + suggest(r.name, known));
        }
      };
      for (auto& kv : m.access.actions) chk(kv.second);
      for (auto& kv : m.access.ownActions) chk(kv.second);
      for (auto& kv : m.access.enter) chk(kv.second);
    }
    return app;
  }

 private:
  std::string file_, src_;
  std::vector<Token> t_;
  size_t p_ = 0;

  [[noreturn]] void fail(const Token& t, const std::string& m) { throw ParseError(file_, t.line, t.col, m); }
  const Token& peek(size_t o = 0) const { return t_[std::min(p_ + o, t_.size() - 1)]; }
  Token next() { Token t = peek(); if (p_ < t_.size() - 1) p_++; return t; }

  static const char* kname(Tk k) {
    switch (k) {
      case Tk::Ident: return "un identificador";
      case Tk::String: return "un texto entre comillas";
      case Tk::Number: return "un número";
      case Tk::LBrace: return "'{'";
      case Tk::RBrace: return "'}'";
      case Tk::LParen: return "'('";
      case Tk::RParen: return "')'";
      case Tk::Colon: return "':'";
      case Tk::Comma: return "','";
      case Tk::Op: return "un operador";
      case Tk::End: return "el fin del archivo";
    }
    return "?";
  }

  Token expect(Tk k, const std::string& what = "") {
    Token t = peek();
    if (t.k != k) {
      std::string w = what.empty() ? kname(k) : what;
      std::string found = t.k == Tk::End ? "el fin del archivo" : "'" + t.text + "'";
      fail(t, "se esperaba " + w + " pero encontré " + found + ".");
    }
    return next();
  }

  void lex(const std::string& s) {
    int line = 1, col = 1;
    size_t i = 0;
    auto adv = [&]() { if (s[i] == '\n') { line++; col = 1; } else if (((unsigned char)s[i] & 0xC0) != 0x80) col++; /* columnas en caracteres, no bytes */ i++; };
    while (i < s.size()) {
      char c = s[i];
      if (std::isspace((unsigned char)c)) { adv(); continue; }
      if (c == '#' || (c == '/' && i + 1 < s.size() && s[i + 1] == '/')) {
        while (i < s.size() && s[i] != '\n') adv();
        continue;
      }
      int l = line, cl = col;
      size_t st = i;
      if (std::isalpha((unsigned char)c) || c == '_') {
        std::string id;
        while (i < s.size() && (std::isalnum((unsigned char)s[i]) || s[i] == '_')) { id += s[i]; adv(); }
        t_.push_back({Tk::Ident, id, l, cl});
      } else if (std::isdigit((unsigned char)c)) {
        std::string n(1, c); adv();
        bool dot = false;
        while (i < s.size() && (std::isdigit((unsigned char)s[i]) || (s[i] == '.' && !dot && i + 1 < s.size() && std::isdigit((unsigned char)s[i + 1])))) {
          if (s[i] == '.') dot = true;
          n += s[i]; adv();
        }
        t_.push_back({Tk::Number, n, l, cl});
      } else if (c == '"') {
        adv();
        std::string v; bool closed = false;
        while (i < s.size()) {
          if (s[i] == '\n') break;
          if (s[i] == '\\' && i + 1 < s.size()) { adv(); v += s[i]; adv(); continue; }
          if (s[i] == '"') { adv(); closed = true; break; }
          v += s[i]; adv();
        }
        if (!closed) throw ParseError(file_, l, cl, "texto sin cerrar: falta la comilla de cierre.");
        t_.push_back({Tk::String, v, l, cl});
      } else if (c == '=' || c == '!' || c == '<' || c == '>' || c == '+' || c == '-' || c == '*' || c == '/' || c == '%') {
        std::string op(1, c);
        adv();
        if ((c == '=' || c == '!' || c == '<' || c == '>') && i < s.size() && s[i] == '=') { op += '='; adv(); }
        else if (c == '-' && i < s.size() && s[i] == '>') { op += '>'; adv(); }
        if (op == "!") throw ParseError(file_, l, cl, "carácter no válido '!'. ¿quisiste decir '!=' (distinto) o 'not'?");
        t_.push_back({Tk::Op, op, l, cl});
      } else {
        Tk k;
        switch (c) {
          case '{': k = Tk::LBrace; break;
          case '}': k = Tk::RBrace; break;
          case '(': k = Tk::LParen; break;
          case ')': k = Tk::RParen; break;
          case ':': k = Tk::Colon; break;
          case ',': k = Tk::Comma; break;
          default: throw ParseError(file_, l, cl, std::string("carácter no válido '") + c + "'.");
        }
        t_.push_back({k, std::string(1, c), l, cl});
        adv();
      }
      t_.back().off = st;
      t_.back().end = i;
    }
    t_.push_back({Tk::End, "", line, col});
  }

  static std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
  }

  // Plural en español: vocal -> +s; z -> ces; termina en s -> igual; otra consonante -> +es.
  static std::string routeFor(const std::string& name) {
    std::string r = lower(name);
    if (r.empty()) return r;
    char c = r.back();
    if (c == 's') return r;
    if (c == 'z') { r.pop_back(); return r + "ces"; }
    if (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' || std::isdigit((unsigned char)c)) return r + "s";
    return r + "es";
  }

  Model parseModel(const App& app) {
    Token nameTok = expect(Tk::Ident, "el nombre del modelo");
    for (auto& m : app.models)
      if (m.name == nameTok.text) fail(nameTok, "el modelo '" + nameTok.text + "' ya existe.");
    if (nameTok.text.rfind("_dpx", 0) == 0) fail(nameTok, "los nombres que empiezan por '_dpx' están reservados para uso interno.");
    Model m;
    m.name = nameTok.text;
    m.route = routeFor(m.name);
    for (auto& o : app.models)
      if (o.route == m.route)
        fail(nameTok, "'" + m.name + "' y '" + o.name + "' generarían la misma ruta /api/" + m.route + ".");
    expect(Tk::LBrace);
    while (peek().k != Tk::RBrace) {
      if (peek().k == Tk::End) fail(peek(), "falta '}' para cerrar el modelo '" + m.name + "'.");
      if (peek().k == Tk::Ident && peek().text == "check" && peek(1).k != Tk::Colon) {
        Token kw = next();
        m.checks.push_back(parseCheck(kw, ""));
        continue;
      }
      if (peek().k == Tk::Ident && peek().text == "flow" && peek(1).k == Tk::Ident && peek(2).k == Tk::LBrace) {
        Token kw = next();
        m.flows.push_back(parseFlow(kw));
        continue;
      }
      if (peek().k == Tk::Ident && peek().text == "access" && peek(1).k == Tk::LBrace) { Token kw = next(); parseAccess(m, kw); continue; }
      if (peek().k == Tk::Ident && peek().text == "unique" && peek(1).k == Tk::LParen) { Token kw = next(); m.uniques.push_back(parseUniqueSet(kw)); continue; }
      if (peek().k == Tk::Ident && peek().text == "no_overlap" && peek(1).k == Tk::Ident) { Token kw = next(); m.overlaps.push_back(parseOverlap(kw)); continue; }
      if (peek().k == Tk::Ident && peek().text == "max_count" && peek(1).k != Tk::Colon) { Token kw = next(); m.maxRules.push_back(parseMaxRule(kw, false)); continue; }
      if (peek().k == Tk::Ident && peek().text == "max_sum" && peek(1).k != Tk::Colon) { Token kw = next(); m.maxRules.push_back(parseMaxRule(kw, true)); continue; }
      m.fields.push_back(parseField(m));
    }
    expect(Tk::RBrace);
    if (m.fields.empty()) fail(nameTok, "el modelo '" + m.name + "' no tiene campos.");
    return m;
  }

  // ---------- expresiones (precedencia: or < and < not < comparación < suma < producto < signo)
  std::string slice(size_t firstTok, size_t lastTok) const {
    if (lastTok < firstTok || lastTok >= t_.size()) return "";
    return src_.substr(t_[firstTok].off, t_[lastTok].end - t_[firstTok].off);
  }
  bool isKw(const char* w) const { return peek().k == Tk::Ident && peek().text == w; }
  bool isOp(std::initializer_list<const char*> ops) const {
    if (peek().k != Tk::Op) return false;
    for (auto o : ops) if (peek().text == o) return true;
    return false;
  }
  static ExprP mk(Expr::Kind k, const Token& t, const std::string& name, std::vector<ExprP> args = {}) {
    auto e = std::make_shared<Expr>();
    e->kind = k; e->name = name; e->args = std::move(args); e->line = t.line; e->col = t.col;
    return e;
  }
  ExprP parseExpr() { return parseOr(); }
  ExprP parseOr() {
    ExprP l = parseAnd();
    while (isKw("or")) { Token t = next(); l = mk(Expr::Binary, t, "or", {l, parseAnd()}); }
    return l;
  }
  ExprP parseAnd() {
    ExprP l = parseNot();
    while (isKw("and")) { Token t = next(); l = mk(Expr::Binary, t, "and", {l, parseNot()}); }
    return l;
  }
  ExprP parseNot() {
    if (isKw("not")) { Token t = next(); return mk(Expr::Unary, t, "not", {parseNot()}); }
    return parseCmp();
  }
  ExprP parseCmp() {
    ExprP l = parseSum();
    if (isOp({"==", "!=", "<", "<=", ">", ">="})) { Token t = next(); return mk(Expr::Binary, t, t.text, {l, parseSum()}); }
    if (isOp({"="})) fail(peek(), "para comparar usa '==' (un solo '=' declara un campo calculado).");
    return l;
  }
  ExprP parseSum() {
    ExprP l = parseTerm();
    while (isOp({"+", "-"})) { Token t = next(); l = mk(Expr::Binary, t, t.text, {l, parseTerm()}); }
    return l;
  }
  ExprP parseTerm() {
    ExprP l = parseUnary();
    while (isOp({"*", "/", "%"})) { Token t = next(); l = mk(Expr::Binary, t, t.text, {l, parseUnary()}); }
    return l;
  }
  ExprP parseUnary() {
    if (isOp({"-"})) { Token t = next(); return mk(Expr::Unary, t, "-", {parseUnary()}); }
    return parsePrimary();
  }
  ExprP parsePrimary() {
    Token t = peek();
    if (t.k == Tk::Number) {
      next();
      auto e = std::make_shared<Expr>();
      e->kind = Expr::Lit; e->lit = Val::num(std::strtod(t.text.c_str(), nullptr)); e->line = t.line; e->col = t.col;
      return e;
    }
    if (t.k == Tk::String) {
      next();
      auto e = std::make_shared<Expr>();
      e->kind = Expr::Lit; e->lit = Val::str(t.text); e->line = t.line; e->col = t.col;
      return e;
    }
    if (t.k == Tk::LParen) {
      next();
      ExprP e = parseExpr();
      expect(Tk::RParen, "')' para cerrar el paréntesis");
      return e;
    }
    if (t.k == Tk::Ident) {
      if (t.text == "and" || t.text == "or" || t.text == "not")
        fail(t, "se esperaba un valor (campo, número, texto o paréntesis) pero encontré '" + t.text + "'.");
      next();
      if (t.text == "true" || t.text == "false" || t.text == "null") {
        auto e = std::make_shared<Expr>();
        e->kind = Expr::Lit; e->line = t.line; e->col = t.col;
        e->lit = t.text == "null" ? Val::null() : Val::boolean(t.text == "true");
        return e;
      }
      if (peek().k == Tk::LParen) {  // llamada a función
        next();
        std::vector<ExprP> args;
        if (peek().k != Tk::RParen) {
          for (;;) {
            args.push_back(parseExpr());
            if (peek().k == Tk::Comma) { next(); continue; }
            break;
          }
        }
        expect(Tk::RParen, "')' al final de los argumentos de " + t.text + "()");
        return mk(Expr::Call, t, t.text, std::move(args));
      }
      return mk(Expr::Ident, t, t.text);
    }
    std::string found = t.k == Tk::End ? "el fin del archivo" : "'" + t.text + "'";
    fail(t, "se esperaba un valor (campo, número, texto o paréntesis) pero encontré " + found + ".");
  }

  Check parseCheck(const Token& kw, const std::string& field) {
    size_t a = p_;
    Check c;
    c.field = field; c.line = kw.line; c.col = kw.col;
    c.expr = parseExpr();
    c.src = slice(a, p_ - 1);
    if (isKw("message")) {
      Token m = next();
      if (peek().k != Tk::String) fail(peek().k == Tk::End ? m : peek(), "después de 'message' va un texto entre comillas, p.ej. message \"debe ser mayor que 0\".");
      c.message = next().text;
    }
    return c;
  }

  static bool isStateTok(const Token& t) { return t.k == Tk::Ident || t.k == Tk::String; }

  // ¿Empieza aquí un elemento propio del modelo (y no una anotación del campo anterior)?
  bool modelItemStart() const {
    if (peek().k != Tk::Ident) return false;
    const std::string& w = peek().text;
    return (w == "flow" && peek(1).k == Tk::Ident && peek(2).k == Tk::LBrace) || (w == "access" && peek(1).k == Tk::LBrace) ||
           (w == "unique" && peek(1).k == Tk::LParen) || (w == "no_overlap" && peek(1).k == Tk::Ident) ||
           (w == "max_count" && peek(1).k != Tk::Colon) || (w == "max_sum" && peek(1).k != Tk::Colon);
  }

  std::vector<RoleRef> parseRoleList() {
    std::vector<RoleRef> out;
    for (;;) {
      Token r = expect(Tk::Ident, "un rol (o 'any' para cualquier usuario con sesión)");
      out.push_back({r.text, r.line, r.col});
      if (peek().k == Tk::Comma) { next(); continue; }
      break;
    }
    if (out.size() > 1)
      for (auto& r : out)
        if (r.name == "any") throw ParseError(file_, r.line, r.col, "'any' ya incluye a todos los roles; no lo combines con otros.");
    return out;
  }

  // access { read any  read own vendedor  create vendedor, admin  update own vendedor  delete admin  enter enviado bodega }
  void parseAccess(Model& m, const Token& kw) {
    if (m.access.declared) fail(kw, "el modelo '" + m.name + "' ya tiene un bloque 'access'.");
    m.access.declared = true;
    m.access.line = kw.line; m.access.col = kw.col;
    expect(Tk::LBrace);
    static const std::vector<std::string> acts = {"read", "create", "update", "delete", "enter"};
    while (peek().k != Tk::RBrace) {
      if (peek().k == Tk::End) fail(peek(), "falta '}' para cerrar el bloque 'access'.");
      Token a = expect(Tk::Ident, "una acción (read, create, update, delete o enter)");
      if (a.text == "enter") {
        Token st = next();
        if (!isStateTok(st)) fail(st, "después de 'enter' va un estado, p.ej.  enter enviado bodega.");
        if (m.access.enter.count(st.text)) fail(st, "ya definiste quién puede entrar en '" + st.text + "'.");
        m.access.enterPos[st.text] = {st.text, st.line, st.col};
        m.access.enter[st.text] = parseRoleList();
      } else if (std::find(acts.begin(), acts.end(), a.text) != acts.end()) {
        if (peek().k == Tk::Ident && peek().text == "own") {
          Token ownKw = next();
          if (a.text == "create")
            fail(ownKw, "'own' solo aplica a read, update o delete (al crear, el campo 'owner' se asigna automáticamente al usuario actual).");
          if (m.access.ownActions.count(a.text))
            fail(a, "ya definiste los roles de '" + a.text + " own'.");
          m.access.ownPos[a.text] = {a.text, a.line, a.col};
          m.access.ownActions[a.text] = parseRoleList();
        } else {
          if (m.access.actions.count(a.text)) fail(a, "ya definiste los roles de '" + a.text + "'.");
          m.access.actions[a.text] = parseRoleList();
        }
      } else {
        fail(a, "acción desconocida '" + a.text + "'." + suggest(a.text, acts) + " Acciones: read, create, update, delete, enter.");
      }
    }
    expect(Tk::RBrace);
  }

  UniqueSet parseUniqueSet(const Token& kw) {
    UniqueSet u;
    u.line = kw.line; u.col = kw.col;
    expect(Tk::LParen);
    for (;;) {
      Token f = expect(Tk::Ident, "el nombre de un campo");
      u.fields.push_back(f.text);
      u.refs.push_back({f.text, f.line, f.col});
      if (peek().k == Tk::Comma) { next(); continue; }
      break;
    }
    expect(Tk::RParen, "')' al final de unique(...)");
    return u;
  }

  // no_overlap inicio, fin [per campo, ...] [ignoring campo v1, v2] [message "..."]
  Overlap parseOverlap(const Token& kw) {
    Overlap o;
    o.line = kw.line; o.col = kw.col;
    Token a = expect(Tk::Ident, "el campo de inicio del rango");
    expect(Tk::Comma, "',' y el campo de fin, p.ej.  no_overlap entrada, salida");
    Token b = expect(Tk::Ident, "el campo de fin del rango");
    o.start = a.text; o.end = b.text;
    o.refs.push_back({a.text, a.line, a.col});
    o.refs.push_back({b.text, b.line, b.col});
    if (peek().k == Tk::Ident && peek().text == "per" && peek(1).k == Tk::Ident) {
      next();
      for (;;) {
        Token g = expect(Tk::Ident, "un campo por el que agrupar");
        o.per.push_back(g.text);
        o.refs.push_back({g.text, g.line, g.col});
        if (peek().k == Tk::Comma) { next(); continue; }
        break;
      }
    }
    if (peek().k == Tk::Ident && peek().text == "ignoring" && peek(1).k == Tk::Ident) {
      next();
      Token f = next();
      o.ignoreField = f.text;
      o.ignoreRefs.push_back({f.text, f.line, f.col});
      for (;;) {
        Token v = next();
        if (!isStateTok(v)) fail(v, "se esperaba un valor (p.ej.  ignoring estado cancelada) pero encontré '" + v.text + "'.");
        o.ignoreValues.push_back(v.text);
        o.ignoreRefs.push_back({v.text, v.line, v.col});
        if (peek().k == Tk::Comma) { next(); continue; }
        break;
      }
    }
    if (peek().k == Tk::Ident && peek().text == "message" && peek(1).k == Tk::String) { next(); o.message = next().text; }
    return o;
  }

  // max_count N [per c1, c2] [ignoring campo v1, v2] [message "..."]
  // max_sum campo, N [per c1, c2] [ignoring campo v1, v2] [message "..."]
  MaxRule parseMaxRule(const Token& kw, bool isSum) {
    MaxRule r;
    r.isSum = isSum;
    r.line = kw.line; r.col = kw.col;
    if (isSum) {
      Token f = expect(Tk::Ident, "el campo numérico a sumar, p.ej. max_sum monto, 5000");
      r.field = f.text;
      r.fieldRef = {f.text, f.line, f.col};
      expect(Tk::Comma, "',' y el tope numérico, p.ej. max_sum monto, 5000");
      Token n = signedNumber("el tope numérico de max_sum");
      r.maxSum = std::strtod(n.text.c_str(), nullptr);
      if (!(r.maxSum > 0)) fail(n, "el tope de max_sum debe ser mayor que 0.");
    } else {
      Token n = signedNumber("un entero ≥ 1, p.ej. max_count 3 per cliente");
      if (n.text.find('.') != std::string::npos) fail(n, "max_count necesita un entero ≥ 1.");
      r.maxCount = std::strtoll(n.text.c_str(), nullptr, 10);
      if (r.maxCount < 1) fail(n, "max_count necesita un entero ≥ 1.");
    }
    if (peek().k == Tk::Ident && peek().text == "per" && peek(1).k == Tk::Ident) {
      next();
      for (;;) {
        Token g = expect(Tk::Ident, "un campo por el que agrupar");
        r.per.push_back(g.text);
        r.perRefs.push_back({g.text, g.line, g.col});
        if (peek().k == Tk::Comma) { next(); continue; }
        break;
      }
    }
    if (peek().k == Tk::Ident && peek().text == "ignoring" && peek(1).k == Tk::Ident) {
      next();
      Token f = next();
      r.ignoreField = f.text;
      r.ignoreRefs.push_back({f.text, f.line, f.col});
      for (;;) {
        Token v = next();
        if (!isStateTok(v)) fail(v, "se esperaba un valor (p.ej.  ignoring estado cancelada) pero encontré '" + v.text + "'.");
        r.ignoreValues.push_back(v.text);
        r.ignoreRefs.push_back({v.text, v.line, v.col});
        if (peek().k == Tk::Comma) { next(); continue; }
        break;
      }
    }
    if (peek().k == Tk::Ident && peek().text == "message" && peek(1).k == Tk::String) { next(); r.message = next().text; }
    return r;
  }

  // Comprobaciones de las reglas entre registros y de los permisos por estado y propiedad.
  void validateModelRules(Model& m) {
    std::vector<std::string> stored;
    for (auto& f : m.fields) if (!f.computed) stored.push_back(f.name);
    auto need = [&](const StateRef& r, const std::string& what) -> const Field* {
      const Field* f = m.find(r.name);
      if (!f) throw ParseError(file_, r.line, r.col, "el campo '" + r.name + "' (" + what + ") no existe en '" + m.name + "'." + suggest(r.name, stored));
      if (f->computed) throw ParseError(file_, r.line, r.col, "'" + r.name + "' es un campo calculado; " + what + " necesita campos guardados.");
      return f;
    };
    auto checkIgnoring = [&](const std::string& ignoreField, const std::vector<StateRef>& ignoreRefs) {
      if (ignoreField.empty()) return;
      const Field* f = need(ignoreRefs[0], "ignoring");
      if (f->type != Type::Enum && f->type != Type::Text)
        throw ParseError(file_, ignoreRefs[0].line, ignoreRefs[0].col, std::string("'ignoring' necesita un campo enum o text, pero '") + f->name + "' es " + typeName(f->type) + ".");
      if (f->type == Type::Enum)
        for (size_t i = 1; i < ignoreRefs.size(); i++)
          if (std::find(f->enumValues.begin(), f->enumValues.end(), ignoreRefs[i].name) == f->enumValues.end())
            throw ParseError(file_, ignoreRefs[i].line, ignoreRefs[i].col, "el valor '" + ignoreRefs[i].name + "' no es un valor de '" + f->name + "'." + suggest(ignoreRefs[i].name, f->enumValues));
    };
    for (auto& u : m.uniques) {
      if (u.fields.size() < 2) throw ParseError(file_, u.line, u.col, "unique(...) necesita al menos dos campos; para uno solo usa la anotación 'unique' en el campo.");
      std::set<std::string> seen;
      for (auto& r : u.refs) {
        need(r, "unique(...)");
        if (!seen.insert(r.name).second) throw ParseError(file_, r.line, r.col, "el campo '" + r.name + "' está repetido en unique(...).");
      }
    }
    for (auto& o : m.overlaps) {
      const Field* a = need(o.refs[0], "no_overlap");
      const Field* b = need(o.refs[1], "no_overlap");
      auto ranged = [](Type t) { return t == Type::Int || t == Type::Decimal || t == Type::Date || t == Type::DateTime; };
      if (!ranged(a->type)) throw ParseError(file_, o.refs[0].line, o.refs[0].col, "no_overlap necesita campos de rango (date, datetime, int o decimal), pero '" + a->name + "' es " + typeName(a->type) + ".");
      if (!ranged(b->type)) throw ParseError(file_, o.refs[1].line, o.refs[1].col, "no_overlap necesita campos de rango (date, datetime, int o decimal), pero '" + b->name + "' es " + typeName(b->type) + ".");
      if (a->name == b->name) throw ParseError(file_, o.refs[1].line, o.refs[1].col, "el inicio y el fin del rango deben ser campos distintos.");
      if (a->type != b->type) throw ParseError(file_, o.refs[1].line, o.refs[1].col, std::string("el inicio y el fin deben ser del mismo tipo (aquí ") + typeName(a->type) + " y " + typeName(b->type) + ").");
      for (size_t i = 2; i < o.refs.size(); i++) {
        need(o.refs[i], "per");
        if (o.refs[i].name == a->name || o.refs[i].name == b->name) throw ParseError(file_, o.refs[i].line, o.refs[i].col, "el campo '" + o.refs[i].name + "' ya es parte del rango; 'per' agrupa por otros campos.");
      }
      checkIgnoring(o.ignoreField, o.ignoreRefs);
    }
    for (auto& mr : m.maxRules) {
      if (mr.isSum) {
        const Field* sf = need(mr.fieldRef, "max_sum");
        if (sf->type != Type::Int && sf->type != Type::Decimal)
          throw ParseError(file_, mr.fieldRef.line, mr.fieldRef.col, "max_sum necesita un campo numérico (int o decimal), pero '" + sf->name + "' es " + typeName(sf->type) + ".");
      }
      std::set<std::string> seen;
      for (auto& pr : mr.perRefs) {
        need(pr, "per");
        if (!seen.insert(pr.name).second) throw ParseError(file_, pr.line, pr.col, "el campo '" + pr.name + "' está repetido en 'per'.");
        if (mr.isSum && pr.name == mr.field) throw ParseError(file_, pr.line, pr.col, "el campo '" + pr.name + "' ya es el campo sumado; 'per' agrupa por otros campos.");
      }
      checkIgnoring(mr.ignoreField, mr.ignoreRefs);
    }
    for (auto& kv : m.access.ownActions) {
      const StateRef& pos = m.access.ownPos.at(kv.first);
      if (m.ownerField.empty())
        throw ParseError(file_, pos.line, pos.col, "'" + kv.first + " own' necesita que el modelo '" + m.name + "' declare un campo 'text owner' (p. ej. creado_por: text owner).");
      auto fullIt = m.access.actions.find(kv.first);
      for (auto& r : kv.second) {
        if (r.name == "admin")
          throw ParseError(file_, r.line, r.col, "'admin' siempre tiene acceso total; no lo pongas en '" + kv.first + " own'.");
        if (fullIt != m.access.actions.end()) {
          for (auto& fr : fullIt->second) {
            if (fr.name == "any" || fr.name == r.name)
              throw ParseError(file_, r.line, r.col, "el rol '" + r.name + "' ya tiene acceso total en '" + kv.first + "'; no lo repitas en '" + kv.first + " own'.");
          }
        }
      }
    }
    for (auto& kv : m.access.enter) {
      bool ok = false;
      std::vector<std::string> all;
      for (auto& fl : m.flows)
        if (const Field* f = m.find(fl.field))
          for (auto& v : f->enumValues) { all.push_back(v); if (v == kv.first) ok = true; }
      if (ok) continue;
      const StateRef& r = m.access.enterPos.at(kv.first);
      throw ParseError(file_, r.line, r.col, m.flows.empty() ? "'enter' necesita un flujo: el modelo '" + m.name + "' no declara ningún 'flow'."
                                                              : "el estado '" + kv.first + "' no pertenece a ningún flujo de '" + m.name + "'." + suggest(kv.first, all));
    }
  }

  // flow campo { a -> b, c   on b set otro = expr   on [a ->] b require cond [message "..."] }
  Flow parseFlow(const Token& kw) {
    Flow fl;
    fl.line = kw.line; fl.col = kw.col;
    Token f = expect(Tk::Ident, "el nombre del campo de estado (un enum)");
    fl.field = f.text; fl.fline = f.line; fl.fcol = f.col;
    expect(Tk::LBrace);
    auto note = [&](const Token& t) {
      fl.refs.push_back({t.text, t.line, t.col});
      if (std::find(fl.order.begin(), fl.order.end(), t.text) == fl.order.end()) fl.order.push_back(t.text);
    };
    while (peek().k != Tk::RBrace) {
      if (peek().k == Tk::End) fail(peek(), "falta '}' para cerrar el flujo '" + fl.field + "'.");
      if (isKw("on") && isStateTok(peek(1)) && peek(2).k == Tk::Ident && peek(2).text == "set") {
        next();
        Token st = next();
        next();  // set
        Token tg = expect(Tk::Ident, "el campo que se asigna, p.ej. on pagado set pagado_en = today()");
        if (!(peek().k == Tk::Op && peek().text == "=")) fail(peek(), "después de '" + tg.text + "' va '=' y una expresión, p.ej. on " + st.text + " set " + tg.text + " = today().");
        next();
        size_t a = p_;
        FlowAction ac;
        ac.state = st.text; ac.target = tg.text;
        ac.sline = st.line; ac.scol = st.col; ac.tline = tg.line; ac.tcol = tg.col;
        ac.expr = parseExpr();
        ac.src = slice(a, p_ - 1);
        fl.refs.push_back({st.text, st.line, st.col});
        fl.actions.push_back(ac);
        continue;
      }
      if (isKw("on") && isStateTok(peek(1)) && peek(2).k == Tk::Ident && peek(2).text == "require") {
        next();
        Token st = next();
        next();  // require
        size_t a = p_;
        FlowGuard fg;
        fg.state = st.text;
        fg.sline = st.line; fg.scol = st.col;
        fg.expr = parseExpr();
        fg.src = slice(a, p_ - 1);
        if (isKw("message")) {
          Token m = next();
          if (peek().k != Tk::String) fail(peek().k == Tk::End ? m : peek(), "después de 'message' va un texto entre comillas.");
          fg.message = next().text;
        }
        fl.refs.push_back({st.text, st.line, st.col});
        fl.guards.push_back(fg);
        continue;
      }
      if (isKw("on") && isStateTok(peek(1)) && peek(2).k == Tk::Op && peek(2).text == "->") {
        next();
        Token fromSt = next();
        next();  // ->
        Token toSt = next();
        if (!isStateTok(toSt)) fail(toSt, "se esperaba un estado destino pero encontré '" + toSt.text + "'.");
        if (!isKw("require"))
          fail(peek(), "después de 'on " + fromSt.text + " -> " + toSt.text + "' va 'require' y una condición.");
        next();  // require
        size_t a = p_;
        FlowGuard fg;
        fg.from = fromSt.text; fg.state = toSt.text;
        fg.fline = fromSt.line; fg.fcol = fromSt.col;
        fg.sline = toSt.line; fg.scol = toSt.col;
        fg.expr = parseExpr();
        fg.src = slice(a, p_ - 1);
        if (isKw("message")) {
          Token m = next();
          if (peek().k != Tk::String) fail(peek().k == Tk::End ? m : peek(), "después de 'message' va un texto entre comillas.");
          fg.message = next().text;
        }
        fl.refs.push_back({fromSt.text, fromSt.line, fromSt.col});
        fl.refs.push_back({toSt.text, toSt.line, toSt.col});
        fl.guards.push_back(fg);
        continue;
      }
      Token from = next();
      if (!isStateTok(from)) fail(from, "se esperaba un estado (por ejemplo: nuevo -> pagado) pero encontré '" + from.text + "'.");
      if (!(peek().k == Tk::Op && peek().text == "->")) fail(peek(), "después del estado '" + from.text + "' va '->' y los estados a los que puede pasar.");
      next();
      if (fl.next.count(from.text)) fail(from, "ya definiste las transiciones de '" + from.text + "'; junta los destinos en una sola línea.");
      note(from);
      std::vector<std::string> targets;
      for (;;) {
        Token to = next();
        if (!isStateTok(to)) fail(to, "se esperaba un estado destino pero encontré '" + to.text + "'.");
        if (to.text == from.text) fail(to, "una transición de '" + from.text + "' a sí mismo no hace falta: conservar el estado siempre se permite.");
        if (std::find(targets.begin(), targets.end(), to.text) != targets.end()) fail(to, "el destino '" + to.text + "' está repetido.");
        targets.push_back(to.text);
        note(to);
        if (peek().k == Tk::Comma) { next(); continue; }
        break;
      }
      fl.next[from.text] = targets;
    }
    expect(Tk::RBrace);
    if (fl.next.empty()) throw ParseError(file_, kw.line, kw.col, "el flujo '" + fl.field + "' no define ninguna transición.");
    return fl;
  }

  // Comprobaciones semánticas de los flujos (el campo, los estados, acciones y condiciones).
  void validateFlows(Model& m) {
    std::vector<std::string> enumFields;
    for (auto& f : m.fields) if (f.type == Type::Enum && !f.computed) enumFields.push_back(f.name);
    std::set<std::string> seen;
    for (auto& fl : m.flows) {
      const Field* f = m.find(fl.field);
      if (!f)
        throw ParseError(file_, fl.fline, fl.fcol, "el flujo apunta al campo '" + fl.field + "', que no existe en '" + m.name + "'." + suggest(fl.field, enumFields));
      if (f->type != Type::Enum || f->computed)
        throw ParseError(file_, fl.fline, fl.fcol, "un flujo necesita un campo enum, pero '" + fl.field + "' es " + typeName(f->type) + ".");
      if (!f->defval)
        throw ParseError(file_, fl.fline, fl.fcol, "el campo '" + fl.field + "' necesita un default: es el estado inicial del flujo (p.ej. default \"" + f->enumValues[0] + "\").");
      if (!seen.insert(fl.field).second)
        throw ParseError(file_, fl.fline, fl.fcol, "el campo '" + fl.field + "' ya tiene un flujo.");
      fl.initial = *f->defval;
      for (auto& r : fl.refs)
        if (std::find(f->enumValues.begin(), f->enumValues.end(), r.name) == f->enumValues.end())
          throw ParseError(file_, r.line, r.col, "el estado '" + r.name + "' no es un valor de '" + fl.field + "'." + suggest(r.name, f->enumValues));
      for (auto& a : fl.actions) {
        const Field* t = m.find(a.target);
        std::vector<std::string> names;
        for (auto& g : m.fields) if (!g.computed && g.name != fl.field) names.push_back(g.name);
        if (!t) throw ParseError(file_, a.tline, a.tcol, "la acción asigna el campo '" + a.target + "', que no existe en '" + m.name + "'." + suggest(a.target, names));
        if (t->computed) throw ParseError(file_, a.tline, a.tcol, "'" + a.target + "' es un campo calculado; no se le puede asignar.");
        if (a.target == fl.field) throw ParseError(file_, a.tline, a.tcol, "una acción no puede cambiar el propio campo de estado '" + fl.field + "'.");
      }
      for (auto& g : fl.guards) {
        if (g.from.empty()) continue;
        auto it = fl.next.find(g.from);
        if (it == fl.next.end() || std::find(it->second.begin(), it->second.end(), g.state) == it->second.end())
          throw ParseError(file_, g.sline, g.scol, "la transición '" + g.from + " -> " + g.state + "' no existe en el flujo '" + fl.field + "'.");
      }
    }
  }

  static EType etypeOf(Type t) {
    switch (t) {
      case Type::Int: case Type::Decimal: case Type::Ref: return EType::Num;
      case Type::Bool: return EType::Bool;
      default: return EType::Text;
    }
  }

  // Comprueba tipos de todas las expresiones del modelo, campos calculados, acciones, condiciones y agregados multimodelo.
  void typecheckModel(const App& app, const Model& m) {
    std::vector<std::string> names, modelNames;
    for (auto& f : m.fields) names.push_back(f.name);
    for (auto& am : app.models) modelNames.push_back(am.name);
    auto checkAgg = [&](const Expr& e, EType& out) -> bool {
      if (e.name != "child_count" && e.name != "child_sum") return false;
      bool isSum = e.name == "child_sum";
      size_t lo = isSum ? 2 : 1, hi = isSum ? 3 : 2;
      if (e.args.size() < lo || e.args.size() > hi)
        throw ExprError(e.line, e.col, "'" + e.name + "' espera " + std::to_string(lo) + " o " + std::to_string(hi) + " argumento(s) y recibió " + std::to_string(e.args.size()) + ".");
      for (auto& arg : e.args)
        if (arg->kind != Expr::Ident)
          throw ExprError(arg->line, arg->col, "'" + e.name + "' espera nombres de modelo y campo (no una expresión).");
      const std::string& childName = e.args[0]->name;
      const Model* cm = app.findModel(childName);
      if (!cm)
        throw ExprError(e.args[0]->line, e.args[0]->col, "el modelo '" + childName + "' (en " + e.name + ") no existe." + suggest(childName, modelNames));
      if (isSum) {
        const std::string& numField = e.args[1]->name;
        const Field* nf = cm->find(numField);
        std::vector<std::string> cnums;
        for (auto& cf : cm->fields) if (!cf.computed && (cf.type == Type::Int || cf.type == Type::Decimal)) cnums.push_back(cf.name);
        if (!nf) throw ExprError(e.args[1]->line, e.args[1]->col, "el campo '" + numField + "' no existe en '" + cm->name + "'." + suggest(numField, cnums));
        if (nf->computed) throw ExprError(e.args[1]->line, e.args[1]->col, "'" + numField + "' es un campo calculado; " + e.name + " necesita un campo guardado.");
        if (nf->type != Type::Int && nf->type != Type::Decimal)
          throw ExprError(e.args[1]->line, e.args[1]->col, e.name + " necesita un campo numérico (int o decimal), pero '" + numField + "' es " + typeName(nf->type) + ".");
      }
      std::vector<const Field*> refs;
      for (auto& cf : cm->fields)
        if (!cf.computed && cf.type == Type::Ref && cf.refModel == m.name) refs.push_back(&cf);
      size_t refIdx = isSum ? 2 : 1;
      if (e.args.size() > refIdx) {
        const std::string& rfName = e.args[refIdx]->name;
        bool ok = false;
        std::vector<std::string> rnames;
        for (auto* rf : refs) { rnames.push_back(rf->name); if (rf->name == rfName) ok = true; }
        if (!ok)
          throw ExprError(e.args[refIdx]->line, e.args[refIdx]->col, "'" + rfName + "' no es un campo 'ref " + m.name + "' guardado de '" + cm->name + "'." + suggest(rfName, rnames));
      } else if (refs.empty()) {
        throw ExprError(e.args[0]->line, e.args[0]->col, "'" + cm->name + "' no tiene ningún campo 'ref " + m.name + "'.");
      } else if (refs.size() > 1) {
        std::string opts;
        for (auto* rf : refs) opts += (opts.empty() ? "" : ", ") + rf->name;
        throw ExprError(e.line, e.col, "'" + cm->name + "' tiene varias referencias a '" + m.name + "'; indica cuál como último argumento (" + opts + ").");
      }
      out = EType::Num;
      return true;
    };
    auto run = [&](const Expr& e, size_t limit) {  // limit: solo se ven los campos con índice < limit
      TypeEnv env;
      env.lookup = [&](const std::string& n, EType& t) {
        for (size_t i = 0; i < m.fields.size() && i < limit; i++) if (m.fields[i].name == n) { t = etypeOf(m.fields[i].type); return true; }
        return false;
      };
      env.unknown = [&](const std::string& n) {
        for (size_t i = limit; i < m.fields.size(); i++)
          if (m.fields[i].name == n) return "el campo '" + n + "' se declara después; un campo calculado solo puede usar campos declarados antes.";
        return "el campo '" + n + "' no existe en el modelo '" + m.name + "'." + suggest(n, names);
      };
      env.hintFn = [&](const std::string& n) { return suggest(n, detail::fnNames()); };
      env.checkSpecial = checkAgg;
      try { return typeCheck(e, env); }
      catch (const ExprError& x) { throw ParseError(file_, x.line, x.col, x.what()); }
    };
    for (size_t i = 0; i < m.fields.size(); i++) {
      const Field& f = m.fields[i];
      if (!f.computed) continue;
      EType t = run(*f.expr, i);
      if (t != etypeOf(f.type) && t != EType::Null)
        throw ParseError(file_, f.expr->line, f.expr->col, std::string("la expresión de '") + f.name + "' da " + etypeName(t) + " pero el campo es " + typeName(f.type) + ".");
    }
    for (auto& fl : m.flows) {
      for (auto& a : fl.actions) {
        EType t = run(*a.expr, m.fields.size());
        const Field* tf = m.find(a.target);
        if (tf && t != etypeOf(tf->type) && t != EType::Null)
          throw ParseError(file_, a.expr->line, a.expr->col, std::string("la acción 'on ") + a.state + " set " + a.target + "' da " + etypeName(t) + " pero el campo es " + typeName(tf->type) + ".");
      }
      for (auto& g : fl.guards) {
        EType t = run(*g.expr, m.fields.size());
        if (t != EType::Bool && t != EType::Null)
          throw ParseError(file_, g.expr->line, g.expr->col, std::string("una condición 'require' debe dar verdadero/falso (aquí da ") + etypeName(t) + ").");
      }
    }
    for (auto& c : m.checks) {
      EType t = run(*c.expr, m.fields.size());
      if (t != EType::Bool && t != EType::Null)
        throw ParseError(file_, c.expr->line, c.expr->col, std::string("una regla 'check' debe dar verdadero/falso (aquí da ") + etypeName(t) + ").");
    }
  }

  Type parseType(const Token& t, Field& f) {
    std::string x = lower(t.text);
    if (x == "int" || x == "integer") return Type::Int;
    if (x == "text" || x == "string") return Type::Text;
    if (x == "decimal" || x == "float" || x == "number") return Type::Decimal;
    if (x == "bool" || x == "boolean") return Type::Bool;
    if (x == "date") return Type::Date;
    if (x == "datetime") return Type::DateTime;
    if (x == "enum") {
      expect(Tk::LParen, "'(' con los valores, p.ej. enum(\"a\", \"b\")");
      for (;;) {
        Token v = expect(Tk::String, "un valor entre comillas");
        if (v.text.empty()) fail(v, "un valor de enum no puede estar vacío.");
        for (auto& e : f.enumValues) if (e == v.text) fail(v, "el valor '" + v.text + "' está repetido en el enum.");
        f.enumValues.push_back(v.text);
        if (peek().k == Tk::Comma) { next(); continue; }
        break;
      }
      expect(Tk::RParen, "')' al final de la lista del enum");
      return Type::Enum;
    }
    if (x == "ref") {
      Token m = expect(Tk::Ident, "el nombre del modelo al que apunta, p.ej. ref Cliente");
      f.refModel = m.text; f.refLine = m.line; f.refCol = m.col;
      return Type::Ref;
    }
    fail(t, "tipo desconocido '" + t.text + "'." + suggest(x, {"int", "text", "decimal", "bool", "date", "datetime", "enum", "ref"}) +
                " Tipos válidos: int, text, decimal, bool, date, datetime, enum, ref.");
  }

  // Número con signo opcional: el '-' es un operador para el lexer.
  Token signedNumber(const std::string& what) {
    if (peek().k == Tk::Op && peek().text == "-" && peek(1).k == Tk::Number) {
      Token m = next(), n = next();
      return Token{Tk::Number, "-" + n.text, m.line, m.col, m.off, n.end};
    }
    return expect(Tk::Number, what);
  }

  double numArg(const std::string& ann) {
    expect(Tk::LParen, "'(' después de '" + ann + "'");
    Token n = signedNumber("un número dentro de " + ann + "(...)");
    expect(Tk::RParen);
    return std::strtod(n.text.c_str(), nullptr);
  }

  Field parseField(Model& m) {
    Token nameTok = expect(Tk::Ident, "el nombre de un campo");
    if (nameTok.text == "id")
      fail(nameTok, "'id' se crea automáticamente en cada modelo; usa otro nombre.");
    if (m.find(nameTok.text)) fail(nameTok, "el campo '" + nameTok.text + "' está repetido en '" + m.name + "'.");
    for (const char* r : {"and", "or", "not", "true", "false", "null"})
      if (nameTok.text == r) fail(nameTok, "'" + nameTok.text + "' es una palabra reservada de las expresiones; usa otro nombre para el campo.");
    Field f;
    f.name = nameTok.text;
    expect(Tk::Colon, "':' después del nombre del campo '" + f.name + "'");
    Token typeTok = expect(Tk::Ident, "un tipo (int, text, decimal, bool, date, datetime, enum, ref)");
    f.type = parseType(typeTok, f);
    if (peek().k == Tk::Op && peek().text == "=") {  // campo calculado
      if (f.type != Type::Int && f.type != Type::Decimal && f.type != Type::Text && f.type != Type::Bool)
        fail(typeTok, "un campo calculado solo puede ser int, decimal, text o bool.");
      next();
      size_t a = p_;
      f.computed = true;
      f.expr = parseExpr();
      f.exprSrc = slice(a, p_ - 1);
      if (peek().k == Tk::Ident && peek(1).k != Tk::Colon && peek().line == t_[p_ - 1].line)
        fail(peek(), "un campo calculado no admite anotaciones (aquí hay '" + peek().text + "').");
      return f;
    }
    static const std::vector<std::string> anns = {"required", "unique", "default", "min", "max", "minlen", "maxlen", "check", "on_delete", "owner"};
    // Un `check` escrito en una línea nueva es una regla del modelo, no del campo anterior.
    while (peek().k == Tk::Ident && peek(1).k != Tk::Colon && !(peek().text == "check" && peek().line != t_[p_ - 1].line) &&
           !modelItemStart()) {  // `flow x {`, `access {`, `unique (`, `no_overlap`, `max_count` y `max_sum` empiezan un elemento del modelo
      Token a = next();
      const std::string& n = a.text;
      if (n == "required") f.required = true;
      else if (n == "unique") f.unique = true;
      else if (n == "owner") {
        if (f.type != Type::Text) fail(a, "'owner' solo aplica a campos 'text'.");
        if (!m.ownerField.empty()) fail(a, "el modelo '" + m.name + "' ya tiene un campo 'owner' ('" + m.ownerField + "').");
        f.owner = true;
        m.ownerField = f.name;
      }
      else if (n == "default") f.defval = parseDefault(f);
      else if (n == "check") m.checks.push_back(parseCheck(a, f.name));
      else if (n == "on_delete") {
        if (f.type != Type::Ref) fail(a, "'on_delete' solo aplica a campos 'ref'.");
        Token mode = expect(Tk::Ident, "'cascade', 'set_null' o 'restrict' después de 'on_delete'");
        if (mode.text == "cascade") f.onDelete = OnDelete::Cascade;
        else if (mode.text == "set_null") f.onDelete = OnDelete::SetNull;
        else if (mode.text == "restrict") f.onDelete = OnDelete::Restrict;
        else fail(mode, "modo 'on_delete' desconocido '" + mode.text + "'." + suggest(mode.text, {"cascade", "set_null", "restrict"}) + " Usa: cascade, set_null o restrict.");
      } else if (n == "min" || n == "max") {
        if (f.type != Type::Int && f.type != Type::Decimal) fail(a, "'" + n + "' solo aplica a int o decimal.");
        (n == "min" ? f.min : f.max) = numArg(n);
      } else if (n == "minlen" || n == "maxlen") {
        if (f.type != Type::Text) fail(a, "'" + n + "' solo aplica a text.");
        (n == "minlen" ? f.minlen : f.maxlen) = (long)numArg(n);
      } else {
        fail(a, "anotación desconocida '" + n + "'." + suggest(n, anns) +
                    " Anotaciones: required, unique, default, min, max, minlen, maxlen, check, on_delete, owner.");
      }
    }
    if (f.min && f.max && *f.min > *f.max) fail(nameTok, "en '" + f.name + "', min es mayor que max.");
    if (f.minlen && f.maxlen && *f.minlen > *f.maxlen) fail(nameTok, "en '" + f.name + "', minlen es mayor que maxlen.");
    if (f.onDelete == OnDelete::SetNull && f.required)
      fail(nameTok, "en '" + f.name + "', 'on_delete set_null' no puede combinarse con 'required'.");
    if (f.owner && f.defval)
      fail(nameTok, "en '" + f.name + "', 'owner' no puede combinarse con 'default'.");
    return f;
  }

  std::string parseDefault(const Field& f) {
    Token v = next();
    if (v.k == Tk::Op && v.text == "-" && peek().k == Tk::Number) {
      Token n = next();
      v = Token{Tk::Number, "-" + n.text, v.line, v.col, v.off, n.end};
    }
    switch (f.type) {
      case Type::Int:
        if (v.k != Tk::Number || v.text.find('.') != std::string::npos)
          fail(v, "el default de '" + f.name + "' debe ser un entero.");
        return v.text;
      case Type::Decimal:
        if (v.k != Tk::Number) fail(v, "el default de '" + f.name + "' debe ser un número.");
        return v.text;
      case Type::Bool:
        if (v.k != Tk::Ident || (v.text != "true" && v.text != "false"))
          fail(v, "el default de '" + f.name + "' debe ser true o false.");
        return v.text;
      case Type::Text:
        if (v.k != Tk::String) fail(v, "el default de '" + f.name + "' debe ir entre comillas.");
        return v.text;
      case Type::Date:
        if (v.k != Tk::String || !validDate(v.text)) fail(v, "el default de '" + f.name + "' debe ser una fecha \"AAAA-MM-DD\" válida.");
        return v.text;
      case Type::DateTime:
        if (v.k != Tk::String || !validDateTime(v.text)) fail(v, "el default de '" + f.name + "' debe ser fecha y hora \"AAAA-MM-DDTHH:MM\" válida.");
        return v.text;
      case Type::Enum: {
        if (v.k != Tk::String || std::find(f.enumValues.begin(), f.enumValues.end(), v.text) == f.enumValues.end()) {
          std::string l;
          for (auto& e : f.enumValues) l += (l.empty() ? "" : ", ") + e;
          fail(v, "el default de '" + f.name + "' debe ser uno de: " + l + ".");
        }
        return v.text;
      }
      case Type::Ref:
        fail(v, "un campo 'ref' no admite default.");
    }
    return "";
  }
};

}  // namespace detail

inline App parse(const std::string& src, const std::string& file = "<memoria>") {
  return detail::Parser(src, file).parse();
}

}  // namespace dpx
