// Pruebas de la extensión que no necesitan VS Code: gramática, configuración, snippets y lógica de diagnósticos.
// Uso: node editors/vscode/test/test.js <ruta-a-dpx>
"use strict";
const fs = require("fs"), path = require("path"), assert = require("assert");
const root = path.join(__dirname, "..");
const dpx = process.argv[2] || "dpx";
let n = 0;
const ok = (name, fn) => { fn(); n++; console.log("  ok  ", name); };
const readJson = (f) => JSON.parse(fs.readFileSync(path.join(root, f), "utf8"));

ok("package.json declara lenguaje, gramática y snippets existentes", () => {
  const p = readJson("package.json"), c = p.contributes;
  assert.deepStrictEqual(c.languages[0].extensions, [".dpx", ".dtp"]);
  for (const f of [c.grammars[0].path, c.snippets[0].path, c.languages[0].configuration, p.main]) assert(fs.existsSync(path.join(root, f)), f);
});
ok("language-configuration y snippets son JSON válido", () => {
  readJson("language-configuration.json");
  const s = readJson("snippets/dpx.code-snippets.json");
  for (const k of Object.keys(s)) assert(s[k].prefix && s[k].body, k);
});

const g = readJson("syntaxes/dpx.tmLanguage.json");
const rx = (name) => { const r = g.repository[name]; const pats = r.patterns || [r]; return pats.filter((p) => p.match).map((p) => new RegExp(p.match, "g")); };
ok("todas las expresiones regulares de la gramática compilan", () => {
  for (const r of Object.values(g.repository)) for (const p of (r.patterns || [r])) { if (p.match) new RegExp(p.match); if (p.begin) { new RegExp(p.begin); new RegExp(p.end); } }
});
const hits = (name, line) => rx(name).flatMap((r) => [...line.matchAll(r)].map((m) => m[0].trim()));
ok("reconoce tipos, anotaciones, números y booleanos", () => {
  assert.deepStrictEqual(hits("type", "  e: enum(\"a\") x: decimal y: datetime z: date"), ["enum", "decimal", "datetime", "date"]);
  assert.deepStrictEqual(hits("annotation", "nombre: text required minlen(2) maxlen(80) min(0) max(9) unique default 1"), ["required", "minlen", "maxlen", "min", "max", "unique", "default"]);
  assert.deepStrictEqual(hits("number", "min(-3) max(99.5)"), ["-3", "99.5"]);
  assert.deepStrictEqual(hits("boolean", "default true false"), ["true", "false"]);
});
ok("reconoce modelo, app, campo y referencia con su nombre", () => {
  assert.strictEqual(new RegExp(g.repository.declaration.patterns[0].match).exec("model Pedido {")[2], "Pedido");
  assert.strictEqual(new RegExp(g.repository.declaration.patterns[1].match).exec("app Tienda")[2], "Tienda");
  assert.strictEqual(new RegExp(g.repository.field.match).exec("  precio: decimal")[1], "precio");
  assert.strictEqual(new RegExp(g.repository.ref.match).exec("c: ref Cliente required")[2], "Cliente");
});
ok("'min' no se confunde con 'minlen' (el orden de la alternancia importa)", () => {
  assert.deepStrictEqual(hits("annotation", "minlen(2)"), ["minlen"]);
  assert.deepStrictEqual(hits("annotation", "maxlen(2)"), ["maxlen"]);
});

const ext = require(path.join(root, "extension.js"));
ok("toDiagnosticData: convierte a posiciones 0-based y conserva la sugerencia", () => {
  const d = ext.toDiagnosticData(JSON.stringify({ ok: false, diagnostics: [{ file: "a.dpx", line: 2, col: 6, message: "tipo desconocido 'txt'. ¿quisiste decir 'text'?", suggestion: "text" }] }));
  assert.deepStrictEqual([d[0].line, d[0].col, d[0].suggestion], [1, 5, "text"]);
  assert.strictEqual(ext.toDiagnosticData("no es json")[0].line, 0);
  assert.deepStrictEqual(ext.toDiagnosticData(JSON.stringify({ ok: true, diagnostics: [] })), []);
});


const LS = require(path.join(root, "language.js"));
const SRC = [
  "app Tienda",                                   // 0
  "db \"t.db\"",                                  // 1
  "",                                             // 2
  "model Pedido {",                               // 3
  "  cliente:  ref Cliente required",             // 4
  "  precio:   decimal min(0)",                   // 5
  "  cantidad: int default 1",                    // 6
  "  nombre:   text required",                    // 7
  "  estado:   enum(\"nuevo\", \"pagado\") default \"nuevo\"", // 8
  "  total:    decimal = precio * cantidad",      // 9
  "  neto:     decimal = ",                       // 10
  "  check precio > 0 message \"debe ser positivo\"", // 11
  "  check ",                                     // 12
  "  # comentario ",                              // 13
  "  otro: ",                                     // 14
  "  extra: int ",                                // 15
  "  nom2: text required ",                       // 16
  "}",                                            // 17
  "",                                             // 18
  "model Cliente {",                              // 19
  "  nombre: text",                               // 20
  "}",                                            // 21
  "",
].join("\n");
const labels = (l, c) => LS.completions(SRC, l, c).map((x) => x.label);
ok("scan: modelos y campos (incluye calculados con su expresión)", () => {
  const ms = LS.scan(SRC);
  assert.deepStrictEqual(ms.map((m) => m.name), ["Pedido", "Cliente"]);
  const tot = ms[0].fields.find((f) => f.name === "total");
  assert.strictEqual(tot.computed, true);
  assert.strictEqual(tot.expr, "precio * cantidad");
  assert.strictEqual(ms[0].fields.find((f) => f.name === "precio").computed, false);
});
ok("completado: arriba del archivo sugiere app, db y model", () => {
  assert.deepStrictEqual(LS.completions("", 0, 0).map((x) => x.label), ["app", "db", "roles", "model"]);
  assert.deepStrictEqual(labels(18, 0), ["app", "db", "roles", "model"]);
});
ok("completado: después de ':' sugiere los 8 tipos (enum y ref con fragmento)", () => {
  const c = LS.completions(SRC, 14, 8);
  assert.deepStrictEqual(c.map((x) => x.label), ["int", "text", "decimal", "bool", "date", "datetime", "enum", "ref"]);
  assert(c.find((x) => x.label === "enum").snippet.includes("enum("));
  assert(c.find((x) => x.label === "ref").snippet.startsWith("ref "));
});
ok("completado: tras 'ref ' sugiere los modelos (también los declarados después)", () => {
  const t = "model A {\n  x: ref \n}\nmodel B { y: text }\nmodel C {\n  z: text\n}\n";
  assert.deepStrictEqual(LS.completions(t, 1, 9).map((x) => x.label), ["A", "B", "C"]);
});
ok("completado: anotaciones filtradas por tipo y sin repetir las ya usadas", () => {
  const num = labels(15, 13), txt = labels(16, 22);
  assert(num.includes("min") && num.includes("max") && !num.includes("minlen") && num.includes("required") && num.includes("check"));
  assert(!txt.includes("required") && txt.includes("unique") && txt.includes("minlen") && !txt.includes("min"));
});
ok("completado: expresión de un campo calculado solo ve campos declarados antes", () => {
  const l = labels(10, SRC.split("\n")[10].length);
  assert(l.includes("precio") && l.includes("cantidad") && l.includes("total"));
  assert(!l.includes("neto"), "no debe ofrecerse a sí mismo ni a los siguientes");
  assert(l.includes("round") && l.includes("upper") && l.includes("today") && l.includes("and") && l.includes("null"));
  assert(!l.includes("message"));
});
ok("completado: en una regla check ve todos los campos y ofrece 'message'", () => {
  const l = labels(12, 8);
  assert(["precio", "total", "neto", "estado", "cliente"].every((n) => l.includes(n)));
  assert(l.includes("message") && l.includes("len"));
  assert.strictEqual(LS.contextAt(SRC, 11, 38).kind, "none", "después de message va un texto, no sugerencias");
});
ok("completado: default de un enum ofrece sus valores", () => {
  const t = "model A {\n  e: enum(\"nuevo\", \"pagado\") default \n}\n";
  assert.deepStrictEqual(LS.completions(t, 1, t.split("\n")[1].length).map((x) => x.label), ['"nuevo"', '"pagado"']);
  const t2 = "model A {\n  e: enum(\"nuevo\", \"pagado\") default \"pa\n}\n";
  assert.deepStrictEqual(LS.completions(t2, 1, t2.split("\n")[1].length).map((x) => x.label), ["nuevo", "pagado"]);
});
ok("completado: línea nueva dentro del modelo sugiere 'check'; comentarios no sugieren nada", () => {
  assert.deepStrictEqual(LS.completions("model A {\n  \n}\n", 1, 2).map((x) => x.label), ["check", "flow", "access", "unique", "no_overlap", "max_count", "max_sum"]);
  assert.deepStrictEqual(labels(13, 8), []);
});
ok("hover: tipos, anotaciones, funciones, palabras clave, campos y modelos", () => {
  const h = (l, c) => LS.hoverAt(SRC, l, c);
  assert(h(5, 14).markdown.includes("decimal"));                       // tipo
  assert(h(4, 28).markdown.includes("required") || h(4, 26).markdown.includes("Obligatorio"));
  assert(h(11, 9).markdown.includes("precio"));                         // campo dentro de check
  assert(LS.hoverAt("model A {\n  t: decimal = round(1.5)\n}\n", 1, 20).markdown.includes("round(número"));
  assert(h(9, 25).markdown.includes("Campo calculado") || h(9, 22).markdown.includes("decimal"));
  assert(LS.hoverAt(SRC, 3, 1).markdown.includes("Declara un modelo"));
  assert(LS.hoverAt(SRC, 3, 8).markdown.includes("model Pedido"));
  assert.strictEqual(LS.hoverAt(SRC, 13, 8), null, "los comentarios no tienen ayuda");
  assert.strictEqual(LS.hoverAt(SRC, 11, 30), null, "los textos entre comillas no tienen ayuda");
});
ok("hover: 'min' es función dentro de una expresión y anotación en un campo", () => {
  const t = "model A {\n  a: int min(1)\n  b: int = min(a, 2)\n}\n";
  assert(LS.hoverAt(t, 1, 11).markdown.includes("Valor mínimo"));
  assert(LS.hoverAt(t, 2, 12).markdown.includes("min(a, b)"));
});
ok("gramática: reglas, operadores y funciones", () => {
  const re = (n, i) => new RegExp((g.repository[n].patterns ? g.repository[n].patterns[i || 0] : g.repository[n]).match, "g");
  assert.deepStrictEqual([..."a check b message \"x\" check".matchAll(re("rule"))].map((m) => m[0]), ["check", "message", "check"]);
  assert.deepStrictEqual([..."x == 1 and not y or z != 2".matchAll(re("operator", 0))].map((m) => m[0]), ["and", "not", "or"]);
  assert.deepStrictEqual([..."a >= 1 + 2 * 3 - 4 / 5 % 6 < 7 = 8".matchAll(re("operator", 1))].map((m) => m[0]), [">=", "+", "*", "-", "/", "%", "<", "="]);
  assert.deepStrictEqual([...("round(a, 2) + upper(b) + today() + length + len (x)").matchAll(re("function"))].map((m) => m[1]), ["round", "upper", "today", "len"]);
  assert(g.patterns.some((p) => p.include === "#rule") && g.patterns.some((p) => p.include === "#function"));
});
const FLOW = [
  "model Pedido {",                                                                    // 0
  "  total: decimal required",                                                         // 1
  '  estado: enum("nuevo", "en proceso", "pagado", "hecho") default "nuevo"',          // 2
  "  pagado_en: date",                                                                 // 3
  "  flow estado {",                                                                   // 4
  '    nuevo -> "en proceso", pagado',                                                 // 5
  "    pagado -> hecho",                                                               // 6
  "    on pagado set pagado_en = today()",                                             // 7
  "  }",                                                                               // 8
  "  check total >= 0",                                                                // 9
  "}",                                                                                 // 10
  "",
].join("\n");
const at = (line, text) => { const l = FLOW.split("\n")[line]; return { line, col: text === undefined ? l.length : l.indexOf(text) + text.length }; };
const flowLabels = (line, col) => LS.completions(FLOW, line, col).map((x) => x.label);
ok("flow: scan() no da el modelo por terminado en la '}' del bloque", () => {
  const m = LS.scan(FLOW)[0];
  assert.strictEqual(m.endLine, 10);
  assert.deepStrictEqual([m.flows[0].field, m.flows[0].startLine, m.flows[0].endLine], ["estado", 4, 8]);
  assert.deepStrictEqual(m.fields.find((f) => f.name === "estado").enumValues, ["nuevo", "en proceso", "pagado", "hecho"]);
  assert.strictEqual(LS.contextAt(FLOW, 9, 2).kind, "modelline", "tras el flujo se sigue dentro del modelo");
});
ok("flow: tras '->' ofrece los estados del enum (con comillas si tienen espacios)", () => {
  const p = at(5, "nuevo -> ");
  assert.deepStrictEqual(flowLabels(p.line, p.col), ["nuevo", '"en proceso"', "pagado", "hecho"]);
});
ok("flow: en una línea vacía del bloque ofrece estados y 'on'", () => {
  const t = FLOW.replace("    pagado -> hecho\n", "    pagado -> hecho\n    \n");
  const l = LS.completions(t, 7, 4).map((x) => x.label);
  assert(l.includes("nuevo") && l.includes("on"), l.join());
});
ok("flow: 'on <estado> set ' ofrece los campos asignables (sin el de estado ni calculados)", () => {
  const t = FLOW.replace("    on pagado set pagado_en = today()", "    on pagado set ");
  const l = LS.completions(t, 7, "    on pagado set ".length).map((x) => x.label);
  assert.deepStrictEqual(l, ["total", "pagado_en"]);
});
ok("flow: tras 'set campo = ' ofrece campos y funciones", () => {
  const p = at(7, "set pagado_en = ");
  const l = flowLabels(p.line, p.col);
  assert(l.includes("today") && l.includes("total") && l.includes("round"));
});
ok("flow: dentro de comillas completa los estados sin duplicar las comillas", () => {
  const t = FLOW.replace('"en proceso", pagado', '"en pr');
  const l = LS.completions(t, 5, '    nuevo -> "en pr'.length).map((x) => x.label);
  assert(l.includes("en proceso") && !l.some((x) => x.startsWith('"')));
});
ok("flow: en el modelo se ofrece 'flow' y 'check'; hover explica flow, on y set", () => {
  const t = "model A {\n  e: enum(\"a\", \"b\") default \"a\"\n  \n}\n";
  const l = LS.completions(t, 2, 2).map((x) => x.label);
  assert(l.includes("flow") && l.includes("check"));
  const h = (line, text) => { const col = FLOW.split("\n")[line].indexOf(text) + 1; return LS.hoverAt(FLOW, line, col); };
  assert(/Flujo de estados/.test(h(4, "flow").markdown));
  assert(/Acción automática/.test(h(7, "on").markdown));
  assert(/campo que se asigna/.test(h(7, "set").markdown));
});
ok("flow: gramática reconoce flow, on…set y la flecha ->", () => {
  const gg = readJson("syntaxes/dpx.tmLanguage.json");
  const fl = gg.repository.flow.patterns.map((q) => new RegExp(q.match, "m"));
  assert(fl[0].test("  flow estado {") && !fl[0].test("  flow: text"));
  const m = fl[1].exec('    on "en proceso" set fecha = today()');
  assert(m && m[2] === '"en proceso"');
  assert.deepStrictEqual([..."a -> b, c - d >= e".matchAll(new RegExp(gg.repository.operator.patterns[1].match, "g"))].map((x) => x[0]), ["->", "-", ">="]);
  assert(gg.patterns.some((q) => q.include === "#flow"));
  const sn = readJson("snippets/dpx.code-snippets.json");
  assert(sn["Flujo de estados"] && sn["Acción al entrar en un estado"]);
});
const HOTEL = [
  "roles recepcion, gerente",                                                          // 0
  "model Reserva {",                                                                   // 1
  "  habitacion: int",                                                                 // 2
  "  entrada: date",                                                                   // 3
  "  salida: date",                                                                    // 4
  '  estado: enum("reservada", "cancelada") default "reservada"',                      // 5
  "  flow estado {",                                                                   // 6
  "    reservada -> cancelada",                                                        // 7
  "  }",                                                                               // 8
  "  no_overlap entrada, salida per habitacion ignoring estado cancelada",             // 9
  "  access {",                                                                        // 10
  "    read any",                                                                      // 11
  "    create recepcion",                                                              // 12
  "    enter cancelada gerente",                                                       // 13
  "  }",                                                                               // 14
  "  check entrada < salida",                                                          // 15
  "}",                                                                                 // 16
  "",
].join("\n");
const withLine = (n, text) => HOTEL.split("\n").map((l, i) => (i === n ? text : l)).join("\n");
const lab = (t, line, col) => LS.completions(t, line, col === undefined ? t.split("\n")[line].length : col).map((x) => x.label);
ok("access: scan() mantiene el modelo abierto y lee los roles declarados", () => {
  const m = LS.scan(HOTEL)[0];
  assert.strictEqual(m.endLine, 16);
  assert.deepStrictEqual([m.accesses[0].startLine, m.accesses[0].endLine], [10, 14]);
  assert.deepStrictEqual(LS.declaredRoles(HOTEL), ["recepcion", "gerente"]);
  assert.strictEqual(LS.contextAt(HOTEL, 15, 2).kind, "modelline", "tras access se sigue dentro del modelo");
  assert.strictEqual(LS.contextAt(HOTEL, 15, "  check entrada < salida".length).kind, "expr", "y las reglas siguen completando expresiones");
});
ok("access: línea vacía → acciones; tras una acción → roles; enter → estados y luego roles", () => {
  assert.deepStrictEqual(lab(withLine(12, "    "), 12), ["read", "create", "update", "delete", "enter"]);
  assert.deepStrictEqual(lab(withLine(12, "    create "), 12), ["recepcion", "gerente", "any", "admin"]);
  assert.deepStrictEqual(lab(withLine(12, "    create recepcion, "), 12), ["recepcion", "gerente", "any", "admin"]);
  assert.deepStrictEqual(lab(withLine(13, "    enter "), 13), ["reservada", "cancelada"]);
  assert.deepStrictEqual(lab(withLine(13, "    enter cancelada "), 13), ["recepcion", "gerente", "any", "admin"]);
  assert(lab(withLine(13, '    enter "can'), 13).includes("cancelada"));
});
ok("no_overlap: campos de rango, per, ignoring (campo y valores) y palabras clave", () => {
  const L = (t) => lab(withLine(9, t), 9);
  assert.deepStrictEqual(L("  no_overlap "), ["habitacion", "entrada", "salida"]);
  assert.deepStrictEqual(L("  no_overlap entrada, "), ["habitacion", "entrada", "salida"]);
  assert.deepStrictEqual(L("  no_overlap entrada, salida "), ["per", "ignoring", "message"]);
  assert.deepStrictEqual(L("  no_overlap entrada, salida per "), ["habitacion", "entrada", "salida", "estado"]);
  assert.deepStrictEqual(L("  no_overlap entrada, salida per habitacion ignoring "), ["estado"]);
  assert.deepStrictEqual(L("  no_overlap entrada, salida per habitacion ignoring estado "), ["reservada", "cancelada"]);
});
ok("unique(...) completa campos guardados; el modelo ofrece access, unique y no_overlap; el nivel superior ofrece roles", () => {
  assert.deepStrictEqual(lab(withLine(15, "  unique ("), 15), ["habitacion", "entrada", "salida", "estado"]);
  const ml = lab(withLine(15, "  "), 15);
  assert(["check", "flow", "access", "unique", "no_overlap"].every((k) => ml.includes(k)), ml.join());
  assert(lab("", 0, 0).includes("roles"));
});
ok("access: hover explica roles, access, no_overlap, per, ignoring, enter y any", () => {
  const h = (line, text) => LS.hoverAt(HOTEL, line, HOTEL.split("\n")[line].indexOf(text) + 1);
  assert(/admin/.test(h(0, "roles").markdown));
  assert(/Permisos del modelo/.test(h(10, "access").markdown));
  assert(/solapen/.test(h(9, "no_overlap").markdown));
  assert(/agrupa/.test(h(9, "per").markdown));
  assert(/ni cuentan/.test(h(9, "ignoring").markdown));
  assert(/pasar a un estado/.test(h(13, "enter").markdown));
  assert(/cualquier usuario/.test(h(11, "any").markdown));
});
ok("access: la gramática reconoce el bloque, roles, unique(...) y no_overlap con per/ignoring/message", () => {
  const gg = readJson("syntaxes/dpx.tmLanguage.json");
  assert(gg.patterns.some((q) => q.include === "#access"));
  const [blk, roles, uniq, ov] = gg.repository.access.patterns;
  assert(new RegExp(blk.begin).test("  access {") && !new RegExp(blk.begin).test("  access: text"));
  assert(new RegExp(roles.match).test("roles a, b") && new RegExp(uniq.match).test("  unique (a, b)") && !new RegExp(uniq.match).test("  unique"));
  assert(new RegExp(ov.begin).test("  no_overlap a, b per c"));
  const act = new RegExp(blk.patterns[1].match, "g");
  assert.deepStrictEqual([..."read create enter update delete".matchAll(act)].map((x) => x[0]), ["read", "create", "enter", "update", "delete"]);
  const sn = readJson("snippets/dpx.code-snippets.json");
  assert(sn["Roles"] && sn["Permisos (access)"] && sn["Único compuesto"] && sn["Sin solapes"]);
});
ok("robustez: ninguna posición del cursor de los ejemplos (ni texto truncado) provoca errores", () => {
  const dir = path.join(root, "..", "..", "examples");
  let n = 0;
  for (const f of fs.readdirSync(dir).filter((x) => x.endsWith(".dpx"))) {
    const text = fs.readFileSync(path.join(dir, f), "utf8");
    const lines = text.split("\n");
    for (let l = 0; l < lines.length; l++) for (let c = 0; c <= lines[l].length; c++) {
      const cs = LS.completions(text, l, c), h = LS.hoverAt(text, l, c);
      assert(Array.isArray(cs)); assert(h === null || typeof h.markdown === "string"); n++;
    }
    for (let cut = 0; cut < text.length; cut += 7) { LS.completions(text.slice(0, cut), text.slice(0, cut).split("\n").length - 1, 0); }
  }
  assert(n > 500, "se recorrieron " + n + " posiciones");
});
ok("snippets nuevos (check, campo con regla, calculado) y comando de vista previa declarados", () => {
  const sn = readJson("snippets/dpx.code-snippets.json");
  for (const k of ["Regla del modelo (check)", "Regla en un campo", "Campo calculado", "Relación con on_delete"]) assert(sn[k], k);
  const cmds = readJson("package.json").contributes.commands.map((c) => c.command);
  assert(cmds.includes("detoprox.preview") && cmds.includes("detoprox.studio"));
  assert.strictEqual(readJson("package.json").version, "1.3.1");
});
ok("on_delete: autocompletado de modos y solo ofrecido en campos ref", () => {
  const t = "model A { x: text }\nmodel B {\n  a: ref A on_delete \n  n: int \n}\n";
  assert.deepStrictEqual(LS.completions(t, 2, 21).map((x) => x.label), ["cascade", "set_null", "restrict"]);
  const refAnns = LS.completions("model A { x: text }\nmodel B {\n  a: ref A \n}\n", 2, 11).map((x) => x.label);
  const intAnns = LS.completions("model B {\n  n: int \n}\n", 1, 9).map((x) => x.label);
  assert(refAnns.includes("on_delete") && !intAnns.includes("on_delete"));
});
ok("funciones v0.11: autocompletado, hover y gramática", () => {
  const fns = LS.completions("model A {\n  d1: date\n  d2: date\n  n: int = \n}\n", 3, 11).map((x) => x.label);
  for (const fn of ["trim", "endswith", "coalesce", "now", "days_between"]) assert(fns.includes(fn), fn);
  assert(LS.hoverAt("model A {\n  n: int = days_between(\"a\", \"b\")\n}\n", 1, 13).markdown.includes("days_between"));
  const fre = new RegExp(g.repository.function.match, "g");
  assert.deepStrictEqual([..."trim(a) + endswith(a,b) + coalesce(a,b) + now() + days_between(a,b)".matchAll(fre)].map((m) => m[1]), ["trim", "endswith", "coalesce", "now", "days_between"]);
});
ok("v1.2.0: owner, own, require, max_count, max_sum, child_count y child_sum", () => {
  const txtAnns = LS.completions("model A {\n  u: text \n}\n", 1, 10).map((x) => x.label);
  const intAnns = LS.completions("model A {\n  n: int \n}\n", 1, 9).map((x) => x.label);
  assert(txtAnns.includes("owner") && !intAnns.includes("owner"));
  const accSrc = "roles vend\nmodel A {\n  u: text owner\n  access {\n    read \n    read own \n    create \n  }\n}\n";
  assert(LS.completions(accSrc, 4, 9).map((x) => x.label).includes("own"));
  assert(!LS.completions(accSrc, 5, 13).map((x) => x.label).includes("own"));
  assert(!LS.completions(accSrc, 6, 11).map((x) => x.label).includes("own"));
  const flSrc = "model A {\n  n: int\n  e: enum(\"a\", \"b\") default \"a\"\n  flow e {\n    a -> b\n    on b \n    on b require \n  }\n}\n";
  assert.deepStrictEqual(LS.completions(flSrc, 5, 9).map((x) => x.label), ["set", "require"]);
  const reqComp = LS.completions(flSrc, 6, 17).map((x) => x.label);
  assert(reqComp.includes("n") && reqComp.includes("child_count") && reqComp.includes("child_sum"));
  const msSrc = "model A {\n  u: text\n  m: decimal\n  max_sum \n  max_count 3 \n}\n";
  assert.deepStrictEqual(LS.completions(msSrc, 3, 10).map((x) => x.label), ["m"]);
  assert.deepStrictEqual(LS.completions(msSrc, 4, 14).map((x) => x.label), ["per", "ignoring", "message"]);
  const fre = new RegExp(g.repository.function.match, "g");
  assert.deepStrictEqual([..."child_count(X) + child_sum(X, m) + min(1, 2) + max(1, 2)".matchAll(fre)].map((m) => m[1]), ["child_count", "child_sum", "min", "max"]);
  assert(/own/.test(LS.hoverAt(accSrc, 5, 10).markdown));
  assert(/max_count/.test(LS.hoverAt(msSrc, 4, 4).markdown));
});

(async () => {
  if (fs.existsSync(dpx)) {
    const bad = await ext.runCheck(dpx, "model A {\n  x: txt\n}\n", "mem.dpx");
    assert.strictEqual(bad.diagnostics.length, 1);
    assert.deepStrictEqual([bad.diagnostics[0].line, bad.diagnostics[0].col, bad.diagnostics[0].suggestion], [1, 5, "text"]);
    n++; console.log("  ok   runCheck con dpx real: texto sin guardar → diagnóstico en línea/columna correctas");
    const good = await ext.runCheck(dpx, "model A { x: text }", "mem.dpx");
    assert.deepStrictEqual(good.diagnostics, []);
    n++; console.log("  ok   runCheck con texto válido → sin diagnósticos");
  }
  const missing = await ext.runCheck("/ruta/que/no/existe/dpx", "model A { x: text }", "m.dpx");
  assert(missing.error && missing.error.includes("detoprox.path"));
  n++; console.log("  ok   runCheck sin dpx instalado → mensaje claro");
  console.log(`\n${n} comprobaciones de la extensión OK`);
})().catch((e) => { console.error("FALLO:", e.message); process.exit(1); });
