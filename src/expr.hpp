// Detoprox — expresiones: AST, comprobación de tipos y evaluador (reglas `check` y campos calculados).
#pragma once
#include <algorithm>
#include <cmath>
#include <ctime>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace dpx {

// Valor en tiempo de ejecución. Null = campo vacío o resultado indefinido.
struct Val {
  enum K { Null, Num, Str, Bool } k = Null;
  double n = 0;
  std::string s;
  bool b = false;
  static Val null() { return Val(); }
  static Val num(double v) { Val x; x.k = Num; x.n = v; return x; }
  static Val str(std::string v) { Val x; x.k = Str; x.s = std::move(v); return x; }
  static Val boolean(bool v) { Val x; x.k = Bool; x.b = v; return x; }
};

enum class EType { Num, Text, Bool, Null };
inline const char* etypeName(EType t) {
  switch (t) {
    case EType::Num: return "número";
    case EType::Text: return "texto";
    case EType::Bool: return "verdadero/falso";
    case EType::Null: return "vacío";
  }
  return "?";
}

struct Expr;
using ExprP = std::shared_ptr<const Expr>;
struct Expr {
  enum Kind { Lit, Ident, Unary, Binary, Call } kind = Lit;
  Val lit;                 // Lit
  std::string name;        // Ident: campo · Unary/Binary: operador · Call: función
  std::vector<ExprP> args; // Unary:1, Binary:2, Call:n
  int line = 0, col = 0;
};

struct ExprError : std::runtime_error {
  int line, col;
  ExprError(int l, int c, const std::string& m) : std::runtime_error(m), line(l), col(c) {}
};

// ---------------------------------------------------------------- evaluación
using Env = std::function<Val(const std::string&)>;

namespace detail {
inline size_t charCount(const std::string& s) {
  size_t n = 0;
  for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++;
  return n;
}
// Mayúsculas/minúsculas para ASCII y Latin-1 (á é í ó ú ñ ü ç …), que cubre el español.
inline std::string ascii(const std::string& s, bool up) {
  std::string o = s;
  for (size_t i = 0; i < o.size(); i++) {
    unsigned char c = (unsigned char)o[i];
    if (up && c >= 'a' && c <= 'z') o[i] = (char)(c - 32);
    else if (!up && c >= 'A' && c <= 'Z') o[i] = (char)(c + 32);
    else if (c == 0xC3 && i + 1 < o.size()) {  // U+00C0–U+00FF en UTF-8
      unsigned char d = (unsigned char)o[i + 1];
      if (up && d >= 0xA0 && d <= 0xBE && d != 0xB7) o[i + 1] = (char)(d - 0x20);
      else if (!up && d >= 0x80 && d <= 0x9E && d != 0x97) o[i + 1] = (char)(d + 0x20);
      i++;
    }
  }
  return o;
}
}  // namespace detail

inline Val evalExpr(const Expr& e, const Env& env) {
  switch (e.kind) {
    case Expr::Lit: return e.lit;
    case Expr::Ident: return env(e.name);
    case Expr::Unary: {
      Val v = evalExpr(*e.args[0], env);
      if (v.k == Val::Null) return Val::null();
      if (e.name == "-") return Val::num(-v.n);
      return Val::boolean(!v.b);  // not
    }
    case Expr::Binary: {
      const std::string& op = e.name;
      if (op == "and" || op == "or") {  // lógica de tres valores con cortocircuito
        bool isAnd = op == "and";
        Val l = evalExpr(*e.args[0], env);
        if (l.k == Val::Bool && l.b != isAnd) return Val::boolean(!isAnd);
        Val r = evalExpr(*e.args[1], env);
        if (r.k == Val::Bool && r.b != isAnd) return Val::boolean(!isAnd);
        if (l.k == Val::Null || r.k == Val::Null) return Val::null();
        return Val::boolean(isAnd);
      }
      Val l = evalExpr(*e.args[0], env), r = evalExpr(*e.args[1], env);
      if (op == "==" || op == "!=") {  // contra vacío se compara la «vacuidad»: x == null
        bool eq;
        if (l.k == Val::Null || r.k == Val::Null) eq = l.k == r.k;
        else if (l.k == Val::Num) eq = l.n == r.n;
        else if (l.k == Val::Str) eq = l.s == r.s;
        else eq = l.b == r.b;
        return Val::boolean(op == "==" ? eq : !eq);
      }
      if (l.k == Val::Null || r.k == Val::Null) return Val::null();
      if (op == "<" || op == "<=" || op == ">" || op == ">=") {
        int c = l.k == Val::Str ? (l.s < r.s ? -1 : l.s > r.s ? 1 : 0) : (l.n < r.n ? -1 : l.n > r.n ? 1 : 0);
        return Val::boolean(op == "<" ? c < 0 : op == "<=" ? c <= 0 : op == ">" ? c > 0 : c >= 0);
      }
      if (op == "+" && l.k == Val::Str) return Val::str(l.s + r.s);
      double a = l.n, b = r.n, x;
      if (op == "+") x = a + b;
      else if (op == "-") x = a - b;
      else if (op == "*") x = a * b;
      else if (b == 0) return Val::null();  // división o resto por cero → vacío
      else x = op == "/" ? a / b : std::fmod(a, b);
      return std::isfinite(x) ? Val::num(x) : Val::null();
    }
    case Expr::Call: {
      const std::string& f = e.name;
      if (f == "if") {
        Val c = evalExpr(*e.args[0], env);
        if (c.k == Val::Null) return Val::null();
        return evalExpr(*e.args[c.b ? 1 : 2], env);
      }
      if (f == "today") {
        std::time_t t = std::time(nullptr);
        std::tm tm{};
        gmtime_r(&t, &tm);
        char buf[16];
        std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm);
        return Val::str(buf);
      }
      std::vector<Val> a;
      for (auto& x : e.args) a.push_back(evalExpr(*x, env));
      for (auto& v : a) if (v.k == Val::Null) return Val::null();
      if (f == "len") return Val::num((double)detail::charCount(a[0].s));
      if (f == "lower") return Val::str(detail::ascii(a[0].s, false));
      if (f == "upper") return Val::str(detail::ascii(a[0].s, true));
      if (f == "contains") return Val::boolean(a[0].s.find(a[1].s) != std::string::npos);
      if (f == "startswith") return Val::boolean(a[0].s.compare(0, a[1].s.size(), a[1].s) == 0);
      if (f == "abs") return Val::num(std::fabs(a[0].n));
      if (f == "min") return Val::num(std::min(a[0].n, a[1].n));
      if (f == "max") return Val::num(std::max(a[0].n, a[1].n));
      if (f == "round") {
        int d = a.size() > 1 ? (int)std::max(0.0, std::min(15.0, std::floor(a[1].n))) : 0;
        double m = std::pow(10.0, d);
        return Val::num(std::round(a[0].n * m) / m);
      }
      return Val::null();
    }
  }
  return Val::null();
}

// ---------------------------------------------------------------- tipos
struct TypeEnv {
  std::function<bool(const std::string&, EType&)> lookup;       // tipo de un campo (false = no existe)
  std::function<std::string(const std::string&)> unknown;       // mensaje completo para un campo desconocido
  std::function<std::string(const std::string&)> hintFn;        // sugerencia para una función desconocida
};

namespace detail {
struct FnSig { const char* name; int minArgs, maxArgs; };
inline const std::vector<std::string>& fnNames() {
  static const std::vector<std::string> n = {"len", "lower", "upper", "contains", "startswith", "abs", "round", "min", "max", "if", "today"};
  return n;
}
}  // namespace detail

inline EType typeCheck(const Expr& e, const TypeEnv& env) {
  auto fail = [&](const std::string& m) { throw ExprError(e.line, e.col, m); };
  auto need = [&](const Expr& x, EType want, const std::string& what) {
    EType t = typeCheck(x, env);
    if (t != want && t != EType::Null) throw ExprError(x.line, x.col, what + " (aquí hay " + etypeName(t) + ")");
    return t;
  };
  switch (e.kind) {
    case Expr::Lit:
      return e.lit.k == Val::Num ? EType::Num : e.lit.k == Val::Str ? EType::Text : e.lit.k == Val::Bool ? EType::Bool : EType::Null;
    case Expr::Ident: {
      EType t;
      if (!env.lookup(e.name, t)) fail(env.unknown ? env.unknown(e.name) : "el campo '" + e.name + "' no existe en este modelo.");
      return t;
    }
    case Expr::Unary:
      if (e.name == "-") { need(*e.args[0], EType::Num, "'-' solo se aplica a números"); return EType::Num; }
      need(*e.args[0], EType::Bool, "'not' necesita una condición (verdadero/falso)");
      return EType::Bool;
    case Expr::Binary: {
      const std::string& op = e.name;
      if (op == "and" || op == "or") {
        need(*e.args[0], EType::Bool, "'" + op + "' necesita condiciones (verdadero/falso) en ambos lados");
        need(*e.args[1], EType::Bool, "'" + op + "' necesita condiciones (verdadero/falso) en ambos lados");
        return EType::Bool;
      }
      EType a = typeCheck(*e.args[0], env), b = typeCheck(*e.args[1], env);
      if (op == "==" || op == "!=") {
        if (a != b && a != EType::Null && b != EType::Null) fail(std::string("no se puede comparar ") + etypeName(a) + " con " + etypeName(b) + ".");
        return EType::Bool;
      }
      if (op == "<" || op == "<=" || op == ">" || op == ">=") {
        if (a == EType::Bool || b == EType::Bool) fail("'" + op + "' no aplica a verdadero/falso.");
        if (a != b && a != EType::Null && b != EType::Null) fail(std::string("no se puede comparar ") + etypeName(a) + " con " + etypeName(b) + ".");
        return EType::Bool;
      }
      if (op == "+") {
        if ((a == EType::Num || a == EType::Null) && (b == EType::Num || b == EType::Null)) return EType::Num;
        if (a == EType::Text && b == EType::Text) return EType::Text;
        fail(std::string("'+' necesita dos números o dos textos (aquí hay ") + etypeName(a) + " y " + etypeName(b) + ").");
      }
      if ((a != EType::Num && a != EType::Null) || (b != EType::Num && b != EType::Null))
        fail("'" + op + "' solo se aplica a números (aquí hay " + etypeName(a == EType::Num || a == EType::Null ? b : a) + ").");
      return EType::Num;
    }
    case Expr::Call: {
      const std::string& f = e.name;
      const auto& names = detail::fnNames();
      if (std::find(names.begin(), names.end(), f) == names.end()) {
        std::string h = env.hintFn ? env.hintFn(f) : "";
        fail("función desconocida '" + f + "'." + h + " Funciones: len, lower, upper, contains, startswith, abs, round, min, max, if, today.");
      }
      size_t n = e.args.size();
      auto arity = [&](size_t lo, size_t hi) {
        if (n < lo || n > hi) fail("'" + f + "' espera " + (lo == hi ? std::to_string(lo) : std::to_string(lo) + " o " + std::to_string(hi)) + " argumento(s) y recibió " + std::to_string(n) + ".");
      };
      if (f == "today") { arity(0, 0); return EType::Text; }
      if (f == "len") { arity(1, 1); need(*e.args[0], EType::Text, "len() necesita un texto"); return EType::Num; }
      if (f == "lower" || f == "upper") { arity(1, 1); need(*e.args[0], EType::Text, f + "() necesita un texto"); return EType::Text; }
      if (f == "contains" || f == "startswith") {
        arity(2, 2);
        need(*e.args[0], EType::Text, f + "() necesita textos");
        need(*e.args[1], EType::Text, f + "() necesita textos");
        return EType::Bool;
      }
      if (f == "abs") { arity(1, 1); need(*e.args[0], EType::Num, "abs() necesita un número"); return EType::Num; }
      if (f == "round") {
        arity(1, 2);
        for (auto& x : e.args) need(*x, EType::Num, "round() necesita números");
        return EType::Num;
      }
      if (f == "min" || f == "max") {
        arity(2, 2);
        for (auto& x : e.args) need(*x, EType::Num, f + "() necesita números");
        return EType::Num;
      }
      // if(condición, a, b)
      arity(3, 3);
      need(*e.args[0], EType::Bool, "la condición de if() debe ser verdadero/falso");
      EType a = typeCheck(*e.args[1], env), b = typeCheck(*e.args[2], env);
      if (a != b && a != EType::Null && b != EType::Null)
        throw ExprError(e.args[2]->line, e.args[2]->col, std::string("las dos ramas de if() deben ser del mismo tipo (aquí hay ") + etypeName(a) + " y " + etypeName(b) + ").");
      return a == EType::Null ? b : a;
    }
  }
  return EType::Null;
}

}  // namespace dpx
