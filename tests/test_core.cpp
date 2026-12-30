// Pruebas unitarias del parser .dtp y del JSON (sin dependencias externas).
#include <cstdio>
#include <map>
#include <string>

#include "../src/dtp.hpp"
#include "../src/fmt.hpp"
#include "../src/json.hpp"
#include "../src/sha256.hpp"

static int fails = 0, total = 0;
#define CHECK(c) do { total++; if (!(c)) { fails++; std::printf("FALLO %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static bool parseFails(const std::string& src, int line, int col, const std::string& contains) {
  try { dpx::parse(src, "t.dtp"); }
  catch (const dpx::ParseError& e) {
    bool ok = e.line == line && e.col == col && e.msg.find(contains) != std::string::npos;
    if (!ok) std::printf("   obtenido %d:%d '%s'\n", e.line, e.col, e.msg.c_str());
    return ok;
  }
  std::printf("   no lanzó error\n");
  return false;
}


// Posición (línea, columna) de la primera aparición de `needle` (texto ASCII).
static void posOf(const std::string& src, const std::string& needle, int& line, int& col) {
  size_t at = src.find(needle);
  line = 1; col = 1;
  for (size_t i = 0; i < at && i < src.size(); i++) { if (src[i] == '\n') { line++; col = 1; } else col++; }
}
static bool failsAt(const std::string& src, const std::string& needle, const std::string& contains) {
  int l, c; posOf(src, needle, l, c);
  return parseFails(src, l, c, contains);
}
using dpx::Val;
// Evalúa el campo calculado `field` de un modelo con los valores dados (los que faltan son vacíos).
static Val evalField(const std::string& src, const std::string& field, std::map<std::string, Val> vals) {
  dpx::App a = dpx::parse(src, "t.dpx");
  const dpx::Field* f = a.models[0].find(field);
  return dpx::evalExpr(*f->expr, [&](const std::string& n) { auto it = vals.find(n); return it == vals.end() ? Val::null() : it->second; });
}
static bool isNum(const Val& v, double x) { return v.k == Val::Num && std::fabs(v.n - x) < 1e-9; }
static bool isStr(const Val& v, const std::string& x) { return v.k == Val::Str && v.s == x; }
static bool isBool(const Val& v, bool x) { return v.k == Val::Bool && v.b == x; }
static bool isNull(const Val& v) { return v.k == Val::Null; }

int main() {
  using namespace dpx;
  {  // caso feliz completo
    App a = parse("# c\napp Tienda\ndb \"x.db\"\nmodel Producto {\n nombre: text required minlen(2) maxlen(10)\n precio: decimal min(0) max(99.5)\n stock: int default 5\n activo: bool default true\n sku: text unique default \"A-1\"\n}\nmodel Categoria { n: text }\n");
    CHECK(a.name == "Tienda");
    CHECK(a.db == "x.db");
    CHECK(a.models.size() == 2);
    CHECK(a.models[0].route == "productos");
    CHECK(a.models[1].route == "categorias");
    auto& f = a.models[0].fields;
    CHECK(f.size() == 5);
    CHECK(f[0].required && *f[0].minlen == 2 && *f[0].maxlen == 10);
    CHECK(f[1].type == Type::Decimal && *f[1].min == 0 && *f[1].max == 99.5);
    CHECK(f[2].type == Type::Int && *f[2].defval == "5");
    CHECK(f[3].type == Type::Bool && *f[3].defval == "true");
    CHECK(f[4].unique && *f[4].defval == "A-1");
  }
  CHECK(parse("model A { x: text }").models[0].route == "as");
  CHECK(parse("model Clientes { x: text }").models[0].route == "clientes");
  CHECK(parse("model Proveedor { x: text }").models[0].route == "proveedores");
  CHECK(parse("model Ciudad { x: text }").models[0].route == "ciudades");
  CHECK(parse("model Luz { x: text }").models[0].route == "luces");
  CHECK(parse("model Usuario { x: text }").models[0].route == "usuarios");
  CHECK(parse("model A { x: String y: Integer z: float w: boolean }").models[0].fields.size() == 4);  // alias
  // errores con posición y sugerencias
  CHECK(parseFails("model A {\n  x: txt\n}", 2, 6, "¿quisiste decir 'text'?"));
  CHECK(parseFails("model A {\n  x: text requird\n}", 2, 11, "¿quisiste decir 'required'?"));
  CHECK(parseFails("modl A { x: text }", 1, 1, "¿quisiste decir 'model'?"));
  CHECK(parseFails("model A {\n  id: int\n}", 2, 3, "automáticamente"));
  CHECK(parseFails("model A {\n  x: text\n  x: int\n}", 3, 3, "repetido"));
  CHECK(parseFails("model A { x: text }\nmodel A { y: text }", 2, 7, "ya existe"));
  CHECK(parseFails("model A { }", 1, 7, "no tiene campos"));
  CHECK(parseFails("model A { x text }", 1, 13, "':'"));
  CHECK(parseFails("model A { x: text", 1, 18, "falta '}'"));
  CHECK(parseFails("model A { x: int default \"a\" }", 1, 26, "entero"));
  CHECK(parseFails("model A { x: text min(1) }", 1, 19, "solo aplica a int"));
  CHECK(parseFails("model A { x: int minlen(1) }", 1, 18, "solo aplica a text"));
  CHECK(parseFails("model A { x: int min(5) max(1) }", 1, 11, "min es mayor"));
  CHECK(parseFails("model A { x: text default \"abc }", 1, 27, "sin cerrar"));
  CHECK(parseFails("model A { x: text @ }", 1, 19, "no válido"));
  CHECK(parseFails("app X", 1, 1, "ningún 'model'"));
  CHECK(parseFails("model Cliente { x: text }\nmodel Clientes { y: text }", 2, 7, "misma ruta"));

  // ---- v0.6: date, datetime, enum, ref
  {
    App a = parse("model Cliente { n: text }\nmodel Pedido {\n c: ref Cliente required\n e: enum(\"a\", \"b\", \"c\") default \"b\"\n f: date default \"2024-02-29\"\n h: datetime default \"2026-03-01T14:30\"\n}\n");
    auto& f = a.models[1].fields;
    CHECK(f[0].type == Type::Ref && f[0].refModel == "Cliente" && f[0].required);
    CHECK(f[1].type == Type::Enum && f[1].enumValues.size() == 3 && *f[1].defval == "b");
    CHECK(f[2].type == Type::Date && *f[2].defval == "2024-02-29");
    CHECK(f[3].type == Type::DateTime);
    CHECK(a.findModel("Cliente") != nullptr && a.findModel("Nada") == nullptr);
  }
  CHECK(parse("model P { c: ref C }\nmodel C { n: text }").models.size() == 2);          // referencia hacia adelante
  CHECK(parse("model Cat { padre: ref Cat }").models[0].fields[0].refModel == "Cat");   // autorreferencia
  CHECK(parseFails("model P { c: ref Clientes }\nmodel Cliente { n: text }", 1, 18, "¿quisiste decir 'Cliente'?"));
  CHECK(parseFails("model P {\n c: ref Nada\n}", 2, 9, "no existe"));
  CHECK(parseFails("model C { n: text }\nmodel P { c: ref C default 1 }", 2, 28, "no admite default"));
  CHECK(parseFails("model P { e: enum(\"a\", \"a\") }", 1, 24, "repetido"));
  CHECK(parseFails("model P { e: enum() }", 1, 19, "valor entre comillas"));
  CHECK(parseFails("model P { e: enum(\"a\", \"b\") default \"z\" }", 1, 37, "debe ser uno de: a, b"));
  CHECK(parseFails("model P { f: date default \"2023-02-29\" }", 1, 27, "fecha"));
  CHECK(parseFails("model P { f: datetime default \"2026-03-01\" }", 1, 31, "fecha y hora"));
  CHECK(parseFails("model P { f: dat }", 1, 14, "¿quisiste decir 'date'?"));
  CHECK(parseFails("db \"café\" model A { x: txt }", 1, 24, "text"));  // columnas en caracteres, no en bytes
  CHECK(validDate("2024-02-29") && validDate("2000-02-29") && validDate("2026-12-31"));
  CHECK(!validDate("2023-02-29") && !validDate("1900-02-29") && !validDate("2026-13-01") && !validDate("2026-04-31") && !validDate("2026-1-1") && !validDate("2026-00-10") && !validDate("2026/01/01") && !validDate(""));
  CHECK(validDateTime("2026-03-01T14:30") && validDateTime("2026-03-01T14:30:15") && validDateTime("2026-03-01T14:30:15.123Z") && validDateTime("2026-03-01T14:30+02:00") && validDateTime("2026-03-01T00:00:00-05:30"));
  CHECK(!validDateTime("2026-03-01 14:30") && !validDateTime("2026-03-01T24:00") && !validDateTime("2026-03-01T14:60") && !validDateTime("2026-03-01T14:30:61") && !validDateTime("2026-03-01T14:30+2:00") && !validDateTime("2026-03-01T14:3") && !validDateTime("2026-03-01T14:30:15.") && !validDateTime("2026-02-30T10:00") && !validDateTime("2026-03-01T14:30Zx"));

  // ---- v0.7: expresiones, check, campos calculados
  {
    auto N = [](double x) { return Val::num(x); };
    const std::string M = "model P { a: decimal b: decimal t: decimal = ";
    CHECK(isNum(evalField(M + "a + b * 2 }", "t", {{"a", N(1)}, {"b", N(3)}}), 7));        // precedencia
    CHECK(isNum(evalField(M + "(a + b) * 2 }", "t", {{"a", N(1)}, {"b", N(3)}}), 8));
    CHECK(isNum(evalField(M + "a - b - 1 }", "t", {{"a", N(10)}, {"b", N(3)}}), 6));       // asociatividad izquierda
    CHECK(isNum(evalField(M + "-a + 5 }", "t", {{"a", N(2)}}), 3));
    CHECK(isNum(evalField(M + "a % b }", "t", {{"a", N(10)}, {"b", N(4)}}), 2));
    CHECK(isNum(evalField(M + "2 * - 3 }", "t", {}), -6));
    CHECK(isNull(evalField(M + "a / b }", "t", {{"a", N(1)}, {"b", N(0)}})));               // división por cero → vacío
    CHECK(isNull(evalField(M + "a % b }", "t", {{"a", N(1)}, {"b", N(0)}})));
    CHECK(isNull(evalField(M + "a + b }", "t", {{"a", N(1)}})));                            // vacío se propaga
    CHECK(isNum(evalField(M + "round(a) }", "t", {{"a", N(2.5)}}), 3));
    CHECK(isNum(evalField(M + "round(a) }", "t", {{"a", N(-2.5)}}), -3));
    CHECK(isNum(evalField(M + "round(a, 2) }", "t", {{"a", N(3.14159)}}), 3.14));
    CHECK(isNum(evalField(M + "abs(a) + min(a, b) + max(a, b) }", "t", {{"a", N(-2)}, {"b", N(5)}}), 2 + -2 + 5));
    const std::string T = "model P { a: text b: text t: text = ";
    CHECK(isStr(evalField(T + "upper(a) + \" \" + lower(b) }", "t", {{"a", Val::str("ab")}, {"b", Val::str("CD")}}), "AB cd"));
    CHECK(isStr(evalField("model P { a: text t: text = upper(a) }", "t", {{"a", Val::str("p\xc3\xa9rez \xc3\xb1" "and\xc3\xba \xc3\xa7")}}), "P\xc3\x89REZ \xc3\x91" "AND\xc3\x9a \xc3\x87"));   // é ñ ú ç
    CHECK(isStr(evalField("model P { a: text t: text = lower(a) }", "t", {{"a", Val::str("\xc3\x81\xc3\x89\xc3\x8d \xc3\x91 ABC")}}), "\xc3\xa1\xc3\xa9\xc3\xad \xc3\xb1 abc"));
    CHECK(isStr(evalField("model P { a: text t: text = upper(a) }", "t", {{"a", Val::str("\xc3\x9f\xc3\xb7\xe6\x97\xa5")}}), "\xc3\x9f\xc3\xb7\xe6\x97\xa5"));  // ß ÷ 日: sin cambios
    CHECK(isNum(evalField("model P { a: text t: int = len(a) }", "t", {{"a", Val::str("\xc3\xb1" "and\xc3\xba")}}), 5));  // caracteres, no bytes
    CHECK(isBool(evalField("model P { a: text t: bool = contains(a, \"an\") }", "t", {{"a", Val::str("ñandú")}}), true));
    CHECK(isBool(evalField("model P { a: text t: bool = startswith(a, \"CO\") }", "t", {{"a", Val::str("COD-1")}}), true));
    CHECK(isStr(evalField("model P { a: decimal t: text = if(a > 0, \"pos\", \"neg\") }", "t", {{"a", N(3)}}), "pos"));
    CHECK(isNum(evalField("model P { a: decimal t: decimal = if(a == 0, 0, 10 / a) }", "t", {{"a", N(0)}}), 0));   // if es perezoso
    CHECK(isNull(evalField("model P { a: decimal t: text = if(a > 0, \"x\", \"y\") }", "t", {})));                 // condición vacía → vacío
    CHECK(isStr(evalField("model P { t: text = today() }", "t", {}), evalField("model P { t: text = today() }", "t", {}).s) && evalField("model P { t: text = today() }", "t", {}).s.size() == 10);
    const std::string B = "model P { a: decimal b: decimal t: bool = ";
    CHECK(isBool(evalField(B + "a > 0 and b > 0 }", "t", {{"a", N(1)}, {"b", N(2)}}), true));
    CHECK(isNull(evalField(B + "a > 0 and b > 0 }", "t", {{"a", N(1)}})));                                 // true y vacío → vacío
    CHECK(isBool(evalField(B + "a > 0 and b > 0 }", "t", {{"a", N(0)}}), false));                          // false y vacío → false
    CHECK(isBool(evalField(B + "a > 0 or b > 0 }", "t", {{"a", N(1)}}), true));                            // true o vacío → true
    CHECK(isNull(evalField(B + "a > 0 or b > 0 }", "t", {{"a", N(0)}})));
    CHECK(isNull(evalField(B + "not (a > 0) }", "t", {})));
    CHECK(isBool(evalField(B + "not (a > 0) }", "t", {{"a", N(-1)}}), true));
    CHECK(isBool(evalField(B + "a == null }", "t", {}), true));                                            // x == null sí se resuelve
    CHECK(isBool(evalField(B + "a == null }", "t", {{"a", N(1)}}), false));
    CHECK(isBool(evalField(B + "a != null }", "t", {{"a", N(1)}}), true));
    CHECK(isBool(evalField(B + "a >= b }", "t", {{"a", N(2)}, {"b", N(2)}}), true));
    CHECK(isBool(evalField("model P { a: text b: text t: bool = a < b }", "t", {{"a", Val::str("2026-01-01")}, {"b", Val::str("2026-02-01")}}), true));
    CHECK(isBool(evalField(B + "true and not false }", "t", {}), true));
  }
  {  // check a nivel de campo y de modelo; el texto original se conserva
    App a = parse("model P {\n  inicio: date\n  fin: date check fin > inicio message \"el fin debe ser posterior\"\n  n: int check n >= 1\n  check (n + 1) > 2 and not (n == 9)\n}\n");
    auto& c = a.models[0].checks;
    CHECK(c.size() == 3);
    CHECK(c[0].field == "fin" && c[0].src == "fin > inicio" && c[0].message == "el fin debe ser posterior");
    CHECK(c[1].field == "n" && c[1].message.empty() && c[1].src == "n >= 1");
    CHECK(c[2].field.empty() && c[2].src == "(n + 1) > 2 and not (n == 9)");
  }
  {  // misma línea = regla del campo; línea nueva = regla del modelo
    App a = parse("model P { a: int check a > 0 b: int\n check a < b\n}");
    CHECK(a.models[0].checks.size() == 2 && a.models[0].checks[0].field == "a" && a.models[0].checks[1].field.empty());
  }
  {  // signos y calculados
    App a = parse("model P { x: int default -5 min(-10) max(-1) y: decimal = x * -1.5 }");
    CHECK(*a.models[0].fields[0].defval == "-5" && *a.models[0].fields[0].min == -10 && *a.models[0].fields[0].max == -1);
    CHECK(a.models[0].fields[1].computed && a.models[0].fields[1].exprSrc == "x * -1.5");
  }
  // errores de expresiones: posición exacta y mensaje
  CHECK(failsAt("model P { precio: decimal t: decimal = precioo * 2 }", "precioo", "¿quisiste decir 'precio'?"));
  CHECK(failsAt("model P { a: decimal t: decimal = a + \"x\" }", "+ \"x\"", "'+' necesita dos números o dos textos"));
  CHECK(failsAt("model P { a: text t: decimal = a * 2 }", "* 2", "solo se aplica a números"));
  CHECK(failsAt("model P { a: decimal b: text c: bool check a == b }", "== b", "no se puede comparar número con texto"));
  CHECK(failsAt("model P { a: bool check a < true }", "< true", "no aplica a verdadero/falso"));
  CHECK(failsAt("model P { a: decimal check a + 1 }", "+ 1", "debe dar verdadero/falso"));
  CHECK(failsAt("model P { a: decimal t: int = a > 1 }", "> 1", "da verdadero/falso pero el campo es int"));
  CHECK(failsAt("model P { a: decimal t: text = a * 2 }", "* 2", "da número pero el campo es text"));
  CHECK(failsAt("model P { t: decimal = b * 2\n b: decimal }", "b * 2", "se declara después"));
  CHECK(failsAt("model P { a: decimal t: decimal = a * 2 required }", "required", "no admite anotaciones"));
  CHECK(failsAt("model P { a: decimal check a = 1 }", "= 1", "usa '=='"));
  CHECK(failsAt("model P { a: text check lenn(a) > 1 }", "lenn", "¿quisiste decir 'len'?"));
  CHECK(failsAt("model P { a: decimal t: decimal = round(a, 1, 2) }", "round", "espera 1 o 2 argumento(s) y recibió 3"));
  CHECK(failsAt("model P { a: decimal t: text = if(a > 0, 1, \"x\") }", "\"x\"", "las dos ramas de if()"));
  CHECK(failsAt("model P { a: decimal check not a }", "a }", "necesita una condición"));
  CHECK(failsAt("model P { a: decimal check a > 1 and a }", "a }", "necesita condiciones"));
  CHECK(failsAt("model P { d: date t: date = d }", "date = d", "solo puede ser int, decimal, text o bool"));
  CHECK(failsAt("model P { and: int }", "and", "palabra reservada"));
  CHECK(failsAt("model P { a: int check a !", "!", "'!='"));
  CHECK(failsAt("model P { a: int check (a > 1 }", "}", "')'"));
  CHECK(failsAt("model P { a: int check a > }", "}", "se esperaba un valor"));
  CHECK(failsAt("model P { a: int check a > 1 message }", "}", "texto entre comillas"));
  CHECK(failsAt("model P { a: int check a > 1 message 5 }", "5", "texto entre comillas"));
  CHECK(failsAt("model P { a: int check b > 1 }", "b > 1", "no existe en el modelo 'P'"));
  CHECK(parseFails("check a > 1", 1, 1, "se esperaba 'app', 'db', 'roles' o 'model'"));
  // un campo llamado "check" sigue siendo válido (va seguido de ':')
  CHECK(parse("model P { check: text }").models[0].fields[0].name == "check");
  // ---- v0.8: flujos de estado
  {
    App a = parse("model Pedido {\n estado: enum(\"nuevo\", \"en proceso\", \"hecho\", \"anulado\") default \"nuevo\"\n fecha: date\n flow estado {\n  nuevo -> \"en proceso\", anulado\n  \"en proceso\" -> hecho\n  on hecho set fecha = today()\n }\n}\n");
    const Flow* f = a.models[0].flowOf("estado");
    CHECK(f != nullptr && f->initial == "nuevo");
    CHECK(f->from("nuevo") && f->from("nuevo")->size() == 2 && (*f->from("nuevo"))[0] == "en proceso");
    CHECK(f->from("en proceso") && (*f->from("en proceso"))[0] == "hecho");
    CHECK(f->from("hecho") == nullptr && f->from("anulado") == nullptr);   // estados finales
    CHECK(f->actions.size() == 1 && f->actions[0].state == "hecho" && f->actions[0].target == "fecha" && f->actions[0].src == "today()");
    CHECK(f->order.size() == 4 && f->order[0] == "nuevo");
  }
  CHECK(parse("model P {\n flow e { a -> b }\n e: enum(\"a\", \"b\") default \"a\"\n}").models[0].flows.size() == 1);   // el flujo puede ir antes del campo
  CHECK(parse("model P { flow: text }").models[0].fields[0].name == "flow");                                              // 'flow' sigue siendo un nombre de campo válido
  CHECK(parse("model P {\n e: enum(\"a\", \"b\") default \"a\" required\n flow e { a -> b }\n}").models[0].fields[0].required);  // el flujo no se confunde con una anotación
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\") default \"a\"\n flow e {\n  a -> c\n }\n}", 4, 8, "no es un valor de 'e'"));
  CHECK(parseFails("model P {\n e: enum(\"alta\",\"baja\") default \"alta\"\n flow e {\n  alta -> baj\n }\n}", 4, 11, "¿quisiste decir 'baja'?"));
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\") default \"a\"\n flow e {\n  a -> b\n  a -> b\n }\n}", 5, 3, "ya definiste las transiciones de 'a'"));
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\")\n flow e {\n  a -> b\n }\n}", 3, 7, "necesita un default"));
  CHECK(parseFails("model P {\n t: text\n flow t {\n  a -> b\n }\n}", 3, 7, "necesita un campo enum"));
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\") default \"a\"\n flow x {\n  a -> b\n }\n}", 3, 7, "¿quisiste decir 'e'?"));
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\") default \"a\"\n flow e {\n  a b\n }\n}", 4, 5, "va '->'"));
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\") default \"a\"\n flow e {\n  a -> a\n }\n}", 4, 8, "a sí mismo"));
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\") default \"a\"\n flow e {\n  a -> b, b\n }\n}", 4, 11, "repetido"));
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\") default \"a\"\n flow e {\n }\n}", 3, 2, "ninguna transición"));
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\") default \"a\"\n flow e {\n  a -> b\n  on b set e = \"a\"\n }\n}", 5, 12, "propio campo de estado"));
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\") default \"a\"\n d: date\n flow e {\n  a -> b\n  on b set d = 5\n }\n}", 6, 16, "da número pero el campo es date"));
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\") default \"a\"\n flow e {\n  a -> b\n  on b set zz = 1\n }\n}", 5, 12, "no existe"));
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\") default \"a\"\n c: int = 1\n flow e {\n  a -> b\n  on b set c = 2\n }\n}", 6, 12, "campo calculado"));
  CHECK(parseFails("model P {\n e: enum(\"a\",\"b\") default \"a\"\n flow e {\n  a -> b\n }\n flow e {\n  b -> a\n }\n}", 6, 7, "ya tiene un flujo"));
  // ---- v0.9: SHA-256 (vectores oficiales FIPS 180-4 / NIST)
  CHECK(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK(sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  CHECK(sha256Hex(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
  CHECK(sha256Hex(std::string(55, 'x')).size() == 64 && sha256Hex(std::string(56, 'x')) != sha256Hex(std::string(57, 'x')));  // fronteras de relleno
  { Sha256 h; h.update("a", 1); h.update("bc", 2); CHECK(h.hex() == sha256Hex("abc")); CHECK(h.hex() == sha256Hex(""));  }  // por partes y reutilizable
  // ---- v0.9: roles, access, unique(...), no_overlap
  {
    App a = parse("roles recepcion, gerente\nmodel Reserva {\n h: int\n e: date\n s: date\n estado: enum(\"a\", \"b\") default \"a\"\n flow estado { a -> b }\n unique (h, e)\n"
                  " no_overlap e, s per h ignoring estado b message \"ocupada\"\n access {\n  read any\n  create recepcion, gerente\n  enter b gerente\n }\n}\n");
    CHECK(a.roles.size() == 2 && a.roles[0] == "recepcion" && a.roles[1] == "gerente");
    auto& m = a.models[0];
    CHECK(m.access.declared && m.access.actions.at("read")[0].name == "any" && m.access.actions.at("create").size() == 2);
    CHECK(m.access.enter.at("b")[0].name == "gerente");
    CHECK(m.uniques.size() == 1 && m.uniques[0].fields.size() == 2 && m.uniques[0].fields[1] == "e");
    CHECK(m.overlaps.size() == 1 && m.overlaps[0].start == "e" && m.overlaps[0].end == "s" && m.overlaps[0].per[0] == "h" && m.overlaps[0].message == "ocupada");
    CHECK(m.overlaps[0].ignoreField == "estado" && m.overlaps[0].ignoreValues.size() == 1 && m.overlaps[0].ignoreValues[0] == "b");
  }
  CHECK(parse("model P {\n x: text unique\n y: text\n unique (x, y)\n}").models[0].uniques.size() == 1);     // la anotación 'unique' no se confunde con unique(...)
  CHECK(parse("model P {\n x: text\n access { read any }\n y: text\n}").models[0].fields.size() == 2);       // access puede ir entre campos
  CHECK(parse("model P {\n a: date\n b: date\n no_overlap a, b\n}").models[0].overlaps[0].per.empty());
  CHECK(parse("model P { unique: text }").models[0].fields[0].name == "unique");                                // sigue siendo un nombre de campo válido
  CHECK(parse("model P { access: text no_overlap: int }").models[0].fields.size() == 2);
  CHECK(parseFails("roles a\nmodel P {\n x: text\n access {\n  read b\n }\n}", 5, 8, "¿quisiste decir 'a'?"));
  CHECK(parseFails("model P {\n x: text\n access {\n  read vendedor\n }\n}", 4, 8, "añade al principio del archivo una línea  roles vendedor"));
  CHECK(parseFails("roles a\nmodel P {\n x: text\n access {\n  reed a\n }\n}", 5, 3, "¿quisiste decir 'read'?"));
  CHECK(parseFails("roles a\nmodel P {\n x: text\n access {\n  read any, a\n }\n}", 5, 8, "'any' ya incluye a todos"));
  CHECK(parseFails("roles a\nmodel P {\n x: text\n access {\n  read a\n  read a\n }\n}", 6, 3, "ya definiste los roles de 'read'"));
  CHECK(parseFails("model P {\n x: text\n access { }\n access { }\n}", 4, 2, "ya tiene un bloque 'access'"));
  CHECK(parseFails("roles a\nmodel P {\n x: text\n access {\n  enter foo a\n }\n}", 5, 9, "'enter' necesita un flujo"));
  CHECK(parseFails("roles a\nmodel P {\n e: enum(\"x\", \"y\") default \"x\"\n flow e { x -> y }\n access {\n  enter z a\n }\n}", 6, 9, "no pertenece a ningún flujo"));
  CHECK(parseFails("roles admin\nmodel P { x: text }", 1, 7, "'admin' ya existe siempre"));
  CHECK(parseFails("roles any\nmodel P { x: text }", 1, 7, "palabra reservada"));
  CHECK(parseFails("roles a, a\nmodel P { x: text }", 1, 10, "repetido"));
  CHECK(parseFails("model _dpx_x { x: text }", 1, 7, "reservados"));
  CHECK(parseFails("model P {\n x: text\n y: text\n unique (x)\n}", 4, 2, "al menos dos campos"));
  CHECK(parseFails("model P {\n x: text\n unique (x, z)\n}", 3, 13, "¿quisiste decir 'x'?"));
  CHECK(parseFails("model P {\n x: text\n unique (x, x)\n}", 3, 13, "repetido"));
  CHECK(parseFails("model P {\n x: text\n c: int = 1\n unique (x, c)\n}", 4, 13, "campo calculado"));
  CHECK(parseFails("model P {\n a: text\n b: date\n no_overlap a, b\n}", 4, 13, "campos de rango"));
  CHECK(parseFails("model P {\n a: date\n b: datetime\n no_overlap a, b\n}", 4, 16, "del mismo tipo"));
  CHECK(parseFails("model P {\n a: date\n no_overlap a, a\n}", 3, 16, "campos distintos"));
  CHECK(parseFails("model P {\n a: date\n b: date\n g: text\n no_overlap a, b per a\n}", 5, 22, "ya es parte del rango"));
  CHECK(parseFails("model P {\n a: date\n b: date\n no_overlap a, b per zz\n}", 4, 22, "no existe"));
  CHECK(parseFails("model P {\n a: date\n b: date\n n: int\n no_overlap a, b ignoring n 1\n}", 5, 29, "se esperaba un valor"));
  CHECK(parseFails("model P {\n a: date\n b: date\n e: enum(\"x\", \"y\")\n no_overlap a, b ignoring e z\n}", 5, 29, "¿quisiste decir 'x'?"));
  CHECK(parseFails("model P {\n a: date\n b: date\n d: date\n no_overlap a, b ignoring d x\n}", 5, 27, "enum o text"));
  // ---- v0.10: HMAC-SHA256 y PBKDF2 (vectores RFC 4231 y de la implementación de referencia)
  CHECK(toHex(HmacSha256(std::string(20, '\x0b')).mac("Hi There")) == "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
  CHECK(toHex(HmacSha256("Jefe").mac("what do ya want for nothing?")) == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
  CHECK(toHex(HmacSha256(std::string(131, '\xaa')).mac("Test Using Larger Than Block-Size Key - Hash Key First")) == "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");
  CHECK(toHex(pbkdf2Sha256("password", "salt", 1, 32)) == "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
  CHECK(toHex(pbkdf2Sha256("password", "salt", 2, 32)) == "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");
  CHECK(toHex(pbkdf2Sha256("password", "salt", 4096, 32)) == "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
  CHECK(toHex(pbkdf2Sha256("passwordPASSWORDpassword", "saltSALTsaltSALTsaltSALTsaltSALTsalt", 4096, 40)) == "348c89dbcbd32b2f32d814b8116e84cf2b17347ebc1800181c4e2a1fb8dd53e1c635518c7dac47e9");   // varios bloques
  CHECK(toHex(pbkdf2Sha256("x", "y", 120000, 32)) == "fe37f648ab5ef999dc5e286f2ea1b9b8d89ddf1a7abb1ee0f1cd55e867caba0e");   // el coste real que usa Detoprox
  // JSON
  using dpx::Json;
  Json j = Json::parse("{\"a\":[1,2.5,-3e2,true,null,\"h\\u00e9\\n\\ud83d\\ude00\"],\"b\":{}}");
  CHECK(j.kind == Json::Obj && j.find("a")->a.size() == 6);
  CHECK(j.find("a")->a[2].n == -300);
  CHECK(j.find("a")->a[5].s == "h\xc3\xa9\n\xf0\x9f\x98\x80");
  CHECK(Json::parse(j.dump()).dump() == j.dump());
  CHECK(Json::num(19.99).dump() == "19.99");
  CHECK(Json::num(3).dump() == "3");
  const char* bad[] = {"", "{", "[1,]", "{\"a\":}", "{'a':1}", "01", "1.", "\"\\x\"", "{\"a\":1} x", "\"\n\"", "\"\\ud800\"", "nul", "[1 2]"};
  for (auto b : bad) { bool threw = false; try { Json::parse(b); } catch (const std::exception&) { threw = true; } CHECK(threw); }
  { std::string deep(200, '['); bool t = false; try { Json::parse(deep); } catch (const std::exception&) { t = true; } CHECK(t); }
  { bool t = false; try { Json::parse("\"\xff\""); } catch (const std::exception&) { t = true; } CHECK(t); }  // UTF-8 inválido

  // ---- v0.11: on_delete y funciones now, days_between, coalesce, trim, endswith
  {
    App a = parse("model A { nombre: text }\nmodel B {\n  a: ref A on_delete cascade\n  a2: ref A on_delete set_null\n  a3: ref A on_delete restrict\n  notas: text\n  t: text = trim(notas)\n  ok: bool = endswith(t, \".pdf\")\n  alt: text = coalesce(notas, \"n/a\")\n  ts: text = now()\n  d1: date\n  d2: date\n  dias: int = days_between(d1, d2)\n}\n");
    CHECK(a.models[1].find("a")->onDelete == dpx::OnDelete::Cascade);
    CHECK(a.models[1].find("a2")->onDelete == dpx::OnDelete::SetNull);
    CHECK(a.models[1].find("a3")->onDelete == dpx::OnDelete::Restrict);
  }
  CHECK(parseFails("model A { x: text }\nmodel B {\n  a: ref A required on_delete set_null\n}", 3, 3, "no puede combinarse"));
  CHECK(parseFails("model P {\n  x: text on_delete cascade\n}", 2, 11, "solo aplica a campos 'ref'"));
  CHECK(parseFails("model A { x: text }\nmodel B {\n  a: ref A on_delete borrar\n}", 3, 22, "modo 'on_delete' desconocido"));
  {
    auto eval = [](const std::string& src, const std::map<std::string, dpx::Val>& env) {
      App a = parse("model T {\n  s: text\n  n: int\n  d1: date\n  d2: date\n  r: " + src + "\n}");
      const auto& f = a.models[0].fields.back();
      return dpx::evalExpr(*f.expr, [&](const std::string& k) { auto it = env.find(k); return it == env.end() ? dpx::Val::null() : it->second; });
    };
    using dpx::Val;
    CHECK(eval("text = trim(s)", {{"s", Val::str("  hola mundo\t\n")}}).s == "hola mundo");
    CHECK(eval("bool = endswith(s, \"pdf\")", {{"s", Val::str("factura.pdf")}}).b == true);
    CHECK(eval("bool = endswith(s, \"doc\")", {{"s", Val::str("factura.pdf")}}).b == false);
    CHECK(eval("text = coalesce(s, \"def\")", {{"s", Val::null()}}).s == "def");
    CHECK(eval("text = coalesce(s, \"def\")", {{"s", Val::str("ok")}}).s == "ok");
    CHECK(eval("int = coalesce(n, 42)", {{"n", Val::null()}}).n == 42);
    CHECK(eval("int = days_between(d1, d2)", {{"d1", Val::str("2024-02-28")}, {"d2", Val::str("2024-03-01")}}).n == 2); // 2024 bisiesto
    CHECK(eval("int = days_between(d1, d2)", {{"d1", Val::str("2023-02-28")}, {"d2", Val::str("2023-03-01")}}).n == 1);
    CHECK(eval("int = days_between(d1, d2)", {{"d1", Val::str("2026-05-10")}, {"d2", Val::str("2026-05-05")}}).n == -5);
    CHECK(eval("int = days_between(d1, d2)", {{"d1", Val::str("no-fecha")}, {"d2", Val::str("2026-05-05")}}).k == Val::Null);
    Val nw = eval("text = now()", {});
    CHECK(nw.k == Val::Str && nw.s.size() == 20 && nw.s[10] == 'T' && nw.s.back() == 'Z');
  }
  CHECK(parseFails("model P {\n  x: text\n  y: int = coalesce(x, 1)\n}", 3, 24, "mismo tipo"));
  CHECK(parseFails("model P {\n  x: int\n  y: int = days_between(x, \"2026-01-01\")\n}", 3, 25, "days_between() necesita"));

  // ---- v0.12: formateador canónico formatDpx (round-trip e idempotencia)
  {
    std::string raw = "# Header\nroles a, b\nmodel Uno {\n  nom: text required\n  n: int min(0) max(10) check n >= 0 message \"ok\"\n}\nmodel Dos {\n  uno: ref Uno required on_delete cascade\n  est: enum(\"en curso\", \"hecho\") default \"en curso\"\n  flow est {\n    \"en curso\" -> hecho\n  }\n  access {\n    read any\n    create a, b\n    enter hecho b\n  }\n}\n";
    App a1 = parse(raw, "f.dpx");
    std::string f1 = dpx::formatDpx(a1, raw);
    App a2 = parse(f1, "f.dpx");
    std::string f2 = dpx::formatDpx(a2, f1);
    CHECK(f1 == f2);
    CHECK(f1.find("# Header") == 0 && f1.find("on_delete cascade") != std::string::npos && f1.find("\"en curso\"") != std::string::npos);
  }

  // ---- v1.2.0: owner, access own, flow require, max_count/max_sum, child_count/child_sum
  // Caso válido sin ambigüedad de refs
  {
    std::string raw = R"(roles vend, sup
model Cliente {
  nombre: text required
  owner_u: text owner
  num_pagos: int = child_count(Pago, cliente)
  total_pagos: decimal = child_sum(Pago, monto, cliente)
  num_ref: int = child_count(Nota)
  sum_ref: decimal = child_sum(Nota, pts)
  access {
    read sup
    read own vend
    create vend, sup
    update own vend
    update sup
    delete own vend
  }
}
model Nota {
  cliente: ref Cliente required
  pts: int
}
model Pago {
  cliente: ref Cliente required
  otro: ref Cliente
  monto: decimal required min(1)
  estado: enum("borrador", "confirmado", "anulado") default "borrador"
  motivo: text
  owner_u: text owner
  flow estado {
    borrador -> confirmado, anulado
    confirmado -> anulado
    on confirmado require monto > 0 message "Monto debe ser positivo"
    on confirmado -> anulado require motivo != "" message "Indica motivo"
  }
  max_count 3 per cliente ignoring estado anulado message "Max 3"
  max_sum monto, 1000 per cliente ignoring estado anulado message "Tope superado"
  access {
    read sup
    read own vend
    create vend
    update own vend
    delete own vend
  }
}
)";
    App a1 = parse(raw, "v12.dpx");
    const auto& cl = a1.models[0];
    const auto& pg = a1.models[2];
    CHECK(cl.ownerField == "owner_u" && cl.find("owner_u")->owner);
    CHECK(cl.access.ownActions.count("read") && cl.access.ownActions.count("update") && cl.access.ownActions.count("delete"));
    CHECK(pg.flows.size() == 1 && pg.flows[0].guards.size() == 2);
    CHECK(pg.flows[0].guards[0].from.empty() && pg.flows[0].guards[0].state == "confirmado" && pg.flows[0].guards[0].message == "Monto debe ser positivo");
    CHECK(pg.flows[0].guards[1].from == "confirmado" && pg.flows[0].guards[1].state == "anulado" && pg.flows[0].guards[1].message == "Indica motivo");
    CHECK(pg.maxRules.size() == 2 && !pg.maxRules[0].isSum && pg.maxRules[0].maxCount == 3 && pg.maxRules[1].isSum && pg.maxRules[1].maxSum == 1000.0);
    // Round-trip e idempotencia de formatDpx
    std::string f1 = dpx::formatDpx(a1, raw);
    App a2 = parse(f1, "v12.dpx");
    std::string f2 = dpx::formatDpx(a2, f1);
    CHECK(f1 == f2);
    CHECK(f1.find("text owner") != std::string::npos);
    CHECK(f1.find("read   own vend") != std::string::npos);
    CHECK(f1.find("on confirmado require ") != std::string::npos);
    CHECK(f1.find("on confirmado -> anulado require ") != std::string::npos);
    CHECK(f1.find("max_count 3 per cliente ignoring estado anulado message \"Max 3\"") != std::string::npos);
    CHECK(f1.find("max_sum monto, 1000 per cliente ignoring estado anulado message \"Tope superado\"") != std::string::npos);
  }
  // Errores de owner / own / require / max_* / child_*
  CHECK(parseFails("model P {\n  x: int owner\n}", 2, 10, "'owner' solo aplica a campos 'text'"));
  CHECK(parseFails("model P {\n  a: text owner\n  b: text owner\n}", 3, 11, "ya tiene un campo 'owner'"));
  CHECK(parseFails("model P {\n  a: text owner default \"x\"\n}", 2, 3, "no puede combinarse con 'default'"));
  CHECK(parseFails("roles a\nmodel P {\n  u: text owner\n  access {\n    create own a\n  }\n}", 5, 12, "'own' solo aplica a read, update o delete"));
  CHECK(parseFails("roles a\nmodel P {\n  x: text\n  access {\n    read own a\n  }\n}", 5, 5, "declare un campo 'text owner'"));
  CHECK(parseFails("roles a\nmodel P {\n  u: text owner\n  access {\n    read own admin\n  }\n}", 5, 14, "siempre tiene acceso total"));
  CHECK(parseFails("roles a\nmodel P {\n  u: text owner\n  access {\n    read a\n    read own a\n  }\n}", 6, 14, "ya tiene acceso total"));
  CHECK(parseFails("roles a\nmodel P {\n  u: text owner\n  access {\n    read any\n    read own a\n  }\n}", 6, 14, "ya tiene acceso total"));
  CHECK(parseFails("model P {\n  e: enum(\"a\", \"b\") default \"a\"\n  flow e {\n    a -> b\n    on b -> a require true\n  }\n}", 5, 13, "la transición 'b -> a' no existe"));
  CHECK(parseFails("model P {\n  e: enum(\"a\", \"b\") default \"a\"\n  n: int\n  flow e {\n    a -> b\n    on b require n + 1\n  }\n}", 6, 20, "debe dar verdadero/falso"));
  CHECK(parseFails("model P {\n  x: text\n  max_count 0\n}", 3, 13, "entero ≥ 1"));
  CHECK(parseFails("model P {\n  x: text\n  max_count -1\n}", 3, 13, "entero ≥ 1"));
  CHECK(parseFails("model P {\n  x: text\n  max_count 1.5\n}", 3, 13, "entero ≥ 1"));
  CHECK(parseFails("model P {\n  monto: decimal\n  max_sum monto, 0\n}", 3, 18, "mayor que 0"));
  CHECK(parseFails("model P {\n  t: text\n  max_sum t, 100\n}", 3, 11, "campo numérico"));
  CHECK(parseFails("model P {\n  n: int\n  c: int = n + 1\n  max_sum c, 100\n}", 4, 11, "campo calculado"));
  CHECK(parseFails("model P {\n  g: text\n  max_count 2 per g, g\n}", 3, 22, "repetido en 'per'"));
  CHECK(parseFails("model P {\n  monto: decimal\n  max_sum monto, 100 per monto\n}", 3, 26, "ya es el campo sumado"));
  CHECK(parseFails("model P {\n  e: enum(\"a\", \"b\")\n  max_count 2 ignoring e c\n}", 3, 26, "no es un valor de 'e'"));
  CHECK(parseFails("model P {\n  c: int = child_count(Nope)\n}", 2, 24, "no existe"));
  CHECK(parseFails("model A { x: text }\nmodel P {\n  c: int = child_count(A)\n}", 3, 24, "no tiene ningún campo 'ref P'"));
  CHECK(parseFails("model P {\n  c: int = child_count(A)\n}\nmodel A {\n  p1: ref P\n  p2: ref P\n}", 2, 12, "tiene varias referencias"));
  CHECK(parseFails("model P {\n  c: int = child_count(A, bad)\n}\nmodel A {\n  p1: ref P\n}", 2, 27, "no es un campo 'ref P'"));
  CHECK(parseFails("model P {\n  s: decimal = child_sum(A, calc)\n}\nmodel A {\n  p: ref P\n  n: int\n  calc: int = n * 2\n}", 2, 29, "campo calculado"));
  CHECK(parseFails("model P {\n  s: decimal = child_sum(A, txt)\n}\nmodel A {\n  p: ref P\n  txt: text\n}", 2, 29, "campo numérico"));

  std::printf("%d/%d comprobaciones OK\n", total - fails, total);
  return fails ? 1 : 0;
}
