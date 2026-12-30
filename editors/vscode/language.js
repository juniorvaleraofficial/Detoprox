// Detoprox — inteligencia del editor (autocompletado y ayuda al pasar el cursor).
// Funciones puras sobre el texto: no dependen de VS Code, así que se prueban con `node`.
"use strict";

const TYPES = {
  int: "Número entero. Alias: `integer`.",
  text: "Texto. Admite `minlen(n)` y `maxlen(n)` (en caracteres). Alias: `string`.",
  decimal: "Número con decimales. Admite `min(n)` y `max(n)`. Alias: `float`, `number`.",
  bool: "Verdadero o falso. Alias: `boolean`.",
  date: "Fecha ISO `AAAA-MM-DD` (se comprueban mes, día y años bisiestos).",
  datetime: "Fecha y hora ISO 8601: `AAAA-MM-DDTHH:MM[:SS][Z|±HH:MM]`.",
  enum: 'Lista cerrada de valores: `enum("nuevo", "pagado")`. Puede llevar `default`.',
  ref: "Relación con otro modelo: `ref Cliente`. Guarda el id; la API comprueba que exista y no deja borrar registros en uso.",
};
const TYPE_ORDER = ["int", "text", "decimal", "bool", "date", "datetime", "enum", "ref"];

const ANNOTATIONS = {
  required: { doc: "Obligatorio: no admite vacío (ni texto vacío)." },
  unique: { doc: "Valor único: los duplicados responden `409`." },
  default: { doc: "Valor al crear si no se envía. Debe tener el tipo del campo." },
  min: { doc: "Valor mínimo (`int` y `decimal`): `min(0)`.", types: ["int", "decimal", "integer", "float", "number"] },
  max: { doc: "Valor máximo (`int` y `decimal`): `max(100)`.", types: ["int", "decimal", "integer", "float", "number"] },
  minlen: { doc: "Longitud mínima en caracteres (`text`): `minlen(2)`.", types: ["text", "string"] },
  maxlen: { doc: "Longitud máxima en caracteres (`text`): `maxlen(80)`.", types: ["text", "string"] },
  check: { doc: 'Regla de validación: `check fin > inicio message "texto"`. Si algún campo está vacío la regla se omite.' },
  on_delete: { doc: "Acción transaccional al borrar el registro referenciado (`ref`): `on_delete restrict | cascade | set_null`.", types: ["ref"] },
  owner: { doc: "Marca un campo `text` como propietario del registro (se asigna automáticamente al usuario de la sesión).", types: ["text", "string"] },
};

const FUNCTIONS = {
  len: { sig: "len(texto) → número", doc: "Cantidad de caracteres." },
  lower: { sig: "lower(texto) → texto", doc: "Minúsculas (ASCII y Latin-1)." },
  upper: { sig: "upper(texto) → texto", doc: "Mayúsculas (ASCII y Latin-1)." },
  trim: { sig: "trim(texto) → texto", doc: "Elimina espacios, tabulaciones y saltos de línea al principio y final." },
  contains: { sig: "contains(texto, parte) → verdadero/falso", doc: "¿El texto contiene la parte?" },
  startswith: { sig: "startswith(texto, prefijo) → verdadero/falso", doc: "¿El texto empieza por el prefijo?" },
  endswith: { sig: "endswith(texto, sufijo) → verdadero/falso", doc: "¿El texto termina con el sufijo?" },
  abs: { sig: "abs(número) → número", doc: "Valor absoluto." },
  round: { sig: "round(número[, decimales]) → número", doc: "Redondea (por defecto a 0 decimales, máximo 15)." },
  min: { sig: "min(a, b) → número", doc: "El menor de dos números." },
  max: { sig: "max(a, b) → número", doc: "El mayor de dos números." },
  if: { sig: "if(condición, a, b) → tipo de a y b", doc: "Devuelve `a` si la condición es verdadera y `b` si es falsa." },
  coalesce: { sig: "coalesce(valor, respaldo) → mismo tipo", doc: "Devuelve `valor` si no está vacío; si no, `respaldo`." },
  today: { sig: "today() → texto", doc: "Fecha de hoy (UTC) como `AAAA-MM-DD`; se compara bien con campos `date`." },
  now: { sig: "now() → texto", doc: "Fecha y hora actual (UTC) ISO 8601 (`AAAA-MM-DDTHH:MM:SSZ`)." },
  days_between: { sig: "days_between(fecha1, fecha2) → número", doc: "Diferencia en días (`fecha2 - fecha1`) entre dos fechas ISO." },
  child_count: { sig: "child_count(ModeloHijo[, campo_ref]) → número", doc: "Cantidad de registros hijos que referencian a este registro." },
  child_sum: { sig: "child_sum(ModeloHijo, campo_num[, campo_ref]) → número", doc: "Suma un campo numérico guardado de los registros hijos." },
};

const KEYWORDS = {
  app: "Nombre de la aplicación: `app Tienda`.",
  db: 'Archivo SQLite: `db "tienda.db"`.',
  model: "Declara un modelo (una tabla y un recurso REST): `model Cliente { ... }`.",
  check: 'Regla de validación del modelo, en una línea nueva: `check noches <= 365 message "máximo 365"`.',
  message: "Mensaje propio de una regla `check` o condición `require`.",
  flow: "Flujo de estados sobre un campo enum: solo se permiten las transiciones declaradas (`flow estado { nuevo -> pagado, cancelado }`). El estado inicial es el `default` del campo; un estado sin salida es final.",
  roles: "Declara los roles de la app: `roles recepcion, gerente`. `admin` existe siempre y puede todo. Los usuarios se crean con `dpx users add`.",
  access: "Permisos del modelo por rol: `read`, `create`, `update`, `delete` (incluye `own`) y `enter <estado>`. `any` = cualquier usuario con sesión. Lo no listado queda solo para admin.",
  no_overlap: "Regla entre registros: `no_overlap inicio, fin per campo ignoring estado cancelada message \"…\"`. Rechaza rangos [inicio, fin) que se solapen con otro registro del mismo `per`; salida y entrada el mismo día no chocan.",
  max_count: "Regla agregada: `max_count N [per campo] [ignoring estado valor] [message \"…\"]`. Limita el máximo de registros por grupo.",
  max_sum: "Regla agregada: `max_sum campo, N [per campo] [ignoring estado valor] [message \"…\"]`. Limita la suma de un campo numérico por grupo.",
  owner: "Anotación para un campo `text`: guarda automáticamente el usuario propietario de la sesión.",
  own: "En `access`: `read|update|delete own rol` permite al rol actuar solo sobre registros donde el campo `owner` coincida con su usuario.",
  per: "En `no_overlap`, `max_count` y `max_sum`: campos por los que se agrupa.",
  ignoring: "En `no_overlap`, `max_count` y `max_sum`: los registros cuyo campo tenga alguno de esos valores ni cuentan ni se ven afectados.",
  enter: "En `access`: quién puede pasar a un estado de un `flow`, p. ej. `enter cancelada gerente`.",
  any: "En `access`: cualquier usuario con sesión, sea cual sea su rol.",
  on: "Acción automática o condición dentro de un `flow`: `on pagado set pagado_en = today()` o `on pagado require total > 0`.",
  set: "En `on <estado> set campo = expresión`: el campo que se asigna.",
  require: "En `flow`: `on [desde ->] estado require condición [message \"…\"]` exige que la condición sea verdadera para entrar en el estado.",
  and: "Y lógico (ambos lados deben ser verdadero/falso).",
  or: "O lógico.",
  not: "Negación lógica.",
  true: "Verdadero.",
  false: "Falso.",
  null: "Vacío. `campo == null` comprueba si está vacío.",
};

function stripComment(s) {
  let q = false;
  for (let i = 0; i < s.length; i++) {
    const c = s[i];
    if (c === '"' && s[i - 1] !== "\\") q = !q;
    else if (!q && (c === "#" || (c === "/" && s[i + 1] === "/"))) return s.slice(0, i);
  }
  return s;
}

function indexOfOutside(s, ch) {
  let q = false;
  for (let i = 0; i < s.length; i++) {
    if (s[i] === '"' && s[i - 1] !== "\\") q = !q;
    else if (!q && s[i] === ch) return i;
  }
  return -1;
}

/** Modelos del texto con sus campos (en varias líneas o en una sola). */
function scan(text) {
  const lines = text.split(/\r?\n/);
  const models = [];
  let cur = null;
  const addFields = (body, i, lineWide) => {
    if (lineWide) {  // modelo en una línea: aproximación por «nombre: tipo»
      for (const f of body.matchAll(/([A-Za-z_]\w*)\s*:\s*([A-Za-z_]\w*)/g)) cur.fields.push({ name: f[1], type: f[2].toLowerCase(), computed: false, line: i, expr: "" });
      return;
    }
    const f = /^\s*([A-Za-z_]\w*)\s*:\s*([A-Za-z_]\w*)(.*)$/.exec(body);
    if (f) {
      const computed = /^\s*=(?!=)/.test(f[3]);
      const par = f[2].toLowerCase() === "enum" ? /^\s*\(([^)]*)\)/.exec(f[3]) : null;
      const enumValues = par ? [...par[1].matchAll(/"((?:[^"\\]|\\.)*)"/g)].map((x) => x[1]) : [];
      cur.fields.push({ name: f[1], type: f[2].toLowerCase(), computed, line: i, expr: computed ? f[3].replace(/^\s*=\s*/, "").trim() : "", enumValues });
    }
  };
  for (let i = 0; i < lines.length; i++) {
    const code = stripComment(lines[i]);
    let m;
    if (!cur && (m = /^\s*model\s+([A-Za-z_]\w*)/.exec(code))) {
      cur = { name: m[1], startLine: i, endLine: Infinity, fields: [], flows: [], openFlow: null, accesses: [], openAccess: null };
      models.push(cur);
      const rest = code.slice(m[0].length);
      const open = indexOfOutside(rest, "{");
      if (open >= 0) {
        const inner = rest.slice(open + 1);
        const close = indexOfOutside(inner, "}");
        addFields(close >= 0 ? inner.slice(0, close) : inner, i, true);
        if (close >= 0) { cur.endLine = i; cur = null; }
      }
      continue;
    }
    if (!cur) continue;
    if (cur.openFlow) {  // dentro de un bloque flow { ... } de varias líneas: su '}' no cierra el modelo
      if (indexOfOutside(code, "}") >= 0) { cur.openFlow.endLine = i; cur.openFlow = null; }
      continue;
    }
    if (cur.openAccess) {  // dentro de un bloque access { ... }: su '}' tampoco cierra el modelo
      if (indexOfOutside(code, "}") >= 0) { cur.openAccess.endLine = i; cur.openAccess = null; }
      continue;
    }
    const am = /^\s*access\s*\{(.*)$/.exec(code);
    if (am) {
      const ac = { startLine: i, endLine: Infinity };
      cur.accesses.push(ac);
      if (indexOfOutside(am[1], "}") >= 0) ac.endLine = i; else cur.openAccess = ac;
      continue;
    }
    const fm = /^\s*flow\s+([A-Za-z_]\w*)\s*\{(.*)$/.exec(code);
    if (fm) {
      const fl = { field: fm[1], startLine: i, endLine: Infinity };
      cur.flows.push(fl);
      if (indexOfOutside(fm[2], "}") >= 0) fl.endLine = i; else cur.openFlow = fl;
      continue;
    }
    const close = indexOfOutside(code, "}");
    addFields(close >= 0 ? code.slice(0, close) : code, i, false);
    if (close >= 0) { cur.endLine = i; cur = null; }
  }
  return models;
}

const NUMERIC = ["int", "decimal", "integer", "float", "number"];

/** Dónde está el cursor: top | type | ref | annotation | expr | enumvalue | modelline | none. */
// Roles declarados con `roles a, b, c` (puede haber varias líneas).
function declaredRoles(text) {
  const out = [];
  for (const l of text.split(/\r?\n/)) {
    const m = /^\s*roles\s+(.+)$/.exec(stripComment(l));
    if (m) for (const r of m[1].split(",")) { const n = r.trim(); if (/^[A-Za-z_]\w*$/.test(n) && !out.includes(n)) out.push(n); }
  }
  return out;
}

// Contexto dentro de un bloque `access { ... }`: acciones, roles (con `own` en read/update/delete) o estados de `enter`.
function contextInAccess(text, line, prefix) {
  const cur = scan(text).find((m) => line >= m.startLine && line <= m.endLine);
  if (!cur) return null;
  const ac = cur.accesses.find((x) => line > x.startLine && line <= x.endLine);
  if (!ac) return null;
  const roles = declaredRoles(text);
  if (/^\s*[A-Za-z_]*$/.test(prefix)) return { kind: "accessaction" };
  if (/^\s*create\s+[A-Za-z_,\s]*$/.test(prefix)) return { kind: "accessrole", roles, withOwn: false };
  if (/^\s*(read|update|delete)\s+own\s+[A-Za-z_,\s]*$/.test(prefix)) return { kind: "accessrole", roles, withOwn: false };
  if (/^\s*(read|update|delete)\s+[A-Za-z_]*$/.test(prefix)) return { kind: "accessrole", roles, withOwn: true };
  if (/^\s*(read|update|delete)\s+[A-Za-z_,\s]*$/.test(prefix)) return { kind: "accessrole", roles, withOwn: false };
  const states = [];
  for (const fl of cur.flows) { const f = cur.fields.find((x) => x.name === fl.field); if (f && f.enumValues) for (const v of f.enumValues) if (!states.includes(v)) states.push(v); }
  if (/^\s*enter\s+[A-Za-z_]*$/.test(prefix)) return { kind: "flowstate", states, inQuotes: false, withOn: false };
  if (/^\s*enter\s+"[^"]*$/.test(prefix)) return { kind: "flowstate", states, inQuotes: true, withOn: false };
  if (/^\s*enter\s+("[^"]*"|[A-Za-z_]\w*)\s+[A-Za-z_,\s]*$/.test(prefix)) return { kind: "accessrole", roles, withOwn: false };
  return { kind: "none", model: cur };
}

// Contexto dentro de un bloque `flow campo { ... }`: estados, acciones set, condiciones require o expresión.
function contextInFlow(text, line, prefix) {
  const cur = scan(text).find((m) => line >= m.startLine && line <= m.endLine);
  if (!cur) return null;
  const fl = cur.flows.find((x) => line > x.startLine && line <= x.endLine);
  if (!fl) return null;
  const fld = cur.fields.find((f) => f.name === fl.field);
  const states = (fld && fld.enumValues) || [];
  const inQuotes = (prefix.match(/"/g) || []).length % 2 === 1;
  const reqIdx = prefix.search(/\brequire\s/);
  if (reqIdx >= 0 && /^\s*on\s+("[^"]*"|[A-Za-z_]\w*)(\s*->\s*("[^"]*"|[A-Za-z_]\w*))?\s+require\s/.test(prefix) && !inQuotes && !/\bmessage\b/.test(prefix.slice(reqIdx)))
    return { kind: "expr", model: cur, limitLine: Infinity };
  if (/^\s*on\s+("[^"]*"|[A-Za-z_]\w*)\s+set\s+[A-Za-z_]\w*\s*=(?!=)/.test(prefix) && !inQuotes) return { kind: "expr", model: cur, limitLine: Infinity };
  if (inQuotes) return { kind: "flowstate", states, inQuotes: true, withOn: false };
  if (/^\s*on\s+("[^"]*"|[A-Za-z_]\w*)\s+[A-Za-z_]*$/.test(prefix)) return { kind: "flowonkw" };
  if (/^\s*on\s+("[^"]*"|[A-Za-z_]\w*)\s+set\s+[A-Za-z_]*$/.test(prefix)) return { kind: "flowtarget", model: cur, flowField: fl.field };
  if (/->/.test(prefix) || /^\s*on\s+[A-Za-z_]*$/.test(prefix)) return { kind: "flowstate", states, inQuotes: false, withOn: false };
  if (/^\s*[A-Za-z_]*$/.test(prefix)) return { kind: "flowstate", states, inQuotes: false, withOn: true };
  return { kind: "none", model: cur };
}

function contextAt(text, line, col) {
  const lines = text.split(/\r?\n/);
  const raw = lines[line] || "";
  const code = stripComment(raw);
  if (col > code.length && code.length < raw.length) return { kind: "none" };       // dentro de un comentario
  const prefix = code.slice(0, col);
  const flowCtx = contextInFlow(text, line, prefix);
  if (flowCtx) return flowCtx;
  const accCtx = contextInAccess(text, line, prefix);
  if (accCtx) return accCtx;
  if ((prefix.match(/"/g) || []).length % 2 === 1) {
    return /\bdefault\s+"[^"]*$/.test(prefix) ? contextEnumValue(text, line, col, prefix) : { kind: "none" }; // dentro de un texto
  }
  const models = scan(text);
  const cur = models.find((m) => line >= m.startLine && line <= m.endLine);
  if (!cur || line === cur.startLine) {
    if (/^\s*[A-Za-z_]*$/.test(prefix)) return { kind: "top", model: cur || null };
    return { kind: "none", model: cur || null };
  }
  if (/^\s*unique\s*\([\w,\s]*$/.test(prefix)) return { kind: "fieldlist", model: cur, filter: "stored" };
  if (/^\s*(no_overlap|max_count|max_sum)\b/.test(prefix)) {
    const iv = /\bignoring\s+([A-Za-z_]\w*)\s+[\w",\s]*$/.exec(prefix);
    if (iv) {
      const f = cur.fields.find((x) => x.name === iv[1]);
      return f && f.enumValues && f.enumValues.length ? { kind: "flowstate", states: f.enumValues, inQuotes: false, withOn: false } : { kind: "none", model: cur };
    }
    if (/\bignoring\s+[A-Za-z_]*$/.test(prefix)) return { kind: "fieldlist", model: cur, filter: "enumtext" };
    if (/\bper\s+[\w,\s]*$/.test(prefix) && !/\bignoring\b/.test(prefix)) return { kind: "fieldlist", model: cur, filter: "stored" };
    if (/^\s*max_sum\s+[A-Za-z_]*$/.test(prefix)) return { kind: "fieldlist", model: cur, filter: "numeric" };
    if (/^\s*max_count\s+-?\d+\s+[A-Za-z_]*$/.test(prefix) || /^\s*max_sum\s+[A-Za-z_]\w*\s*,\s*-?\d+(?:\.\d+)?\s+[A-Za-z_]*$/.test(prefix)) return { kind: "overlapkw" };
    if (/^\s*no_overlap\s+[A-Za-z_]*$/.test(prefix) || /^\s*no_overlap\s+[A-Za-z_]\w*\s*,\s*[A-Za-z_]*$/.test(prefix)) return { kind: "fieldlist", model: cur, filter: "range" };
    if (/^\s*no_overlap\s+[A-Za-z_]\w*\s*,\s*[A-Za-z_]\w*\s+[A-Za-z_]*$/.test(prefix)) return { kind: "overlapkw" };
    return { kind: "none", model: cur };
  }
  if (/:\s*ref\s+[A-Za-z_]*$/.test(prefix)) return { kind: "ref", model: cur };
  if (/\bon_delete\s+[A-Za-z_]*$/.test(prefix)) return { kind: "ondeletemode", model: cur };
  const comp = /^\s*[A-Za-z_]\w*\s*:\s*(?:int|integer|decimal|float|number|text|string|bool|boolean)\s*=(?!=)/.exec(prefix);
  if (comp) return { kind: "expr", model: cur, limitLine: line };                      // solo campos declarados antes
  const ck = prefix.lastIndexOf("check");
  if (ck >= 0 && /(^|\s)check\s/.test(prefix.slice(Math.max(0, ck - 1))) && !/\bmessage\b/.test(prefix.slice(ck))) return { kind: "expr", model: cur, limitLine: Infinity };
  if (/\bdefault\s+[A-Za-z_]*$/.test(prefix) || /\bdefault\s+$/.test(prefix)) return contextEnumValue(text, line, col, prefix);
  if (/^\s*[A-Za-z_]\w*\s*:\s*[A-Za-z_]*$/.test(prefix)) return { kind: "type", model: cur };
  const fm = /^\s*[A-Za-z_]\w*\s*:\s*([A-Za-z_]\w*)/.exec(prefix);
  if (fm) {
    let after = prefix.slice(fm[0].length);
    let depth = 0;
    for (const c of after) depth += c === "(" ? 1 : c === ")" ? -1 : 0;
    if (depth === 0 && /\s+[A-Za-z_]*$/.test(after)) return { kind: "annotation", model: cur, typeName: fm[1].toLowerCase(), already: prefix };
    return { kind: "none", model: cur };
  }
  if (/^\s*[A-Za-z_]*$/.test(prefix)) return { kind: "modelline", model: cur };
  return { kind: "none", model: cur };
}

function contextEnumValue(text, line, col, prefix) {
  const raw = stripComment(text.split(/\r?\n/)[line] || "");
  const m = /enum\(([^)]*)\)/.exec(raw);
  if (!m) return { kind: "none" };
  const values = [...m[1].matchAll(/"((?:[^"\\]|\\.)*)"/g)].map((x) => x[1]);
  return { kind: "enumvalue", values, inQuotes: (prefix.match(/"/g) || []).length % 2 === 1 };
}

const item = (label, kind, detail, doc, snippet) => ({ label, kind, detail: detail || "", doc: doc || "", snippet: snippet || null });

function exprItems(ctx) {
  const items = [];
  const fields = ctx.model ? ctx.model.fields.filter((f) => f.line < ctx.limitLine || ctx.limitLine === Infinity) : [];
  for (const f of fields) items.push(item(f.name, "field", f.type + (f.computed ? " (calculado)" : ""), ""));
  for (const [n, f] of Object.entries(FUNCTIONS)) items.push(item(n, "function", f.sig, f.doc, (n === "today" || n === "now") ? `${n}()` : `${n}($0)`));
  for (const k of ["and", "or", "not", "true", "false", "null"]) items.push(item(k, "keyword", "", KEYWORDS[k]));
  if (ctx.limitLine === Infinity) items.push(item("message", "keyword", "", KEYWORDS.message, 'message "$0"'));
  return items;
}

/** Sugerencias en la posición (línea y columna base 0). */
function completions(text, line, col) {
  const ctx = contextAt(text, line, col);
  switch (ctx.kind) {
    case "ondeletemode":
      return [
        item("cascade", "value", "on_delete", "Borra en cascada los registros hijos."),
        item("set_null", "value", "on_delete", "Pone la referencia en null (no compatible con required)."),
        item("restrict", "value", "on_delete", "Impide borrar si existen registros dependientes (por defecto)."),
      ];
    case "flowonkw":
      return [
        item("set", "keyword", "acción", KEYWORDS.set, "set ${1:campo} = ${2:today()}"),
        item("require", "keyword", "condición", KEYWORDS.require, "require ${1:condición}"),
      ];
    case "accessaction":
      return ["read", "create", "update", "delete", "enter"].map((a) => item(a, "keyword", "permiso", a === "enter" ? KEYWORDS.enter : "Quién puede " + { read: "leer (listar, ver, exportar CSV)", create: "crear (incluye importar CSV)", update: "actualizar (y hacer transiciones de un flow)", delete: "borrar" }[a] + ".", a === "enter" ? "enter ${1:estado} ${2:rol}" : a + " ${1:rol}"));
    case "accessrole": {
      const out = [];
      if (ctx.withOwn) out.push(item("own", "keyword", "solo registros propios", KEYWORDS.own));
      out.push(...ctx.roles.map((r) => item(r, "value", "rol", "")), item("any", "keyword", "cualquier usuario con sesión", KEYWORDS.any), item("admin", "value", "rol implícito", "Siempre puede todo."));
      return out;
    }
    case "fieldlist": {
      const ok = { stored: (f) => !f.computed, numeric: (f) => !f.computed && NUMERIC.includes(f.type), range: (f) => !f.computed && ["date", "datetime", "int", "integer", "decimal", "float", "number"].includes(f.type), enumtext: (f) => !f.computed && ["enum", "text", "string"].includes(f.type) }[ctx.filter];
      return ctx.model.fields.filter(ok).map((f) => item(f.name, "field", f.type, ""));
    }
    case "overlapkw":
      return [item("per", "keyword", "agrupar", KEYWORDS.per, "per ${1:campo}"), item("ignoring", "keyword", "ignorar estados", KEYWORDS.ignoring, "ignoring ${1:estado} ${2:cancelada}"), item("message", "keyword", "mensaje", KEYWORDS.message, 'message "$0"')];
    case "top":
      return ["app", "db", "roles", "model"].map((k) => item(k, "keyword", "", KEYWORDS[k], k === "model" ? "model ${1:Nombre} {\n  $0\n}" : k === "roles" ? "roles ${1:recepcion}, ${2:gerente}" : null));
    case "type":
      return TYPE_ORDER.map((t) => item(t, "type", "tipo", TYPES[t], t === "enum" ? 'enum("${1:a}", "${2:b}")' : t === "ref" ? "ref ${1:Modelo}" : null));
    case "ref": {
      const names = scan(text).map((m) => m.name);
      return names.map((n) => item(n, "model", "modelo", ""));
    }
    case "annotation": {
      const used = ctx.already || "";
      return Object.entries(ANNOTATIONS)
        .filter(([n, a]) => (!a.types || a.types.includes(ctx.typeName)) && !new RegExp(`\\b${n}\\b`).test(used.replace(/^\s*[A-Za-z_]\w*\s*:/, "")))
        .map(([n, a]) => item(n, "annotation", "anotación", a.doc, ["min", "max", "minlen", "maxlen"].includes(n) ? `${n}($0)` : null));
    }
    case "expr":
      return exprItems(ctx);
    case "enumvalue":
      return ctx.values.map((v) => item(ctx.inQuotes ? v : JSON.stringify(v), "value", "valor del enum", ""));
    case "flowstate": {
      const out = ctx.states.map((v) => item(ctx.inQuotes || /^[A-Za-z_]\w*$/.test(v) ? v : JSON.stringify(v), "value", "estado", ""));
      if (ctx.withOn) out.push(item("on", "keyword", "acción", KEYWORDS.on, "on ${1:estado} set ${2:campo} = ${3:today()}"));
      return out;
    }
    case "flowtarget":
      return ctx.model.fields.filter((f) => !f.computed && f.name !== ctx.flowField).map((f) => item(f.name, "field", f.type, ""));
    case "modelline":
      return [
        item("check", "keyword", "regla", KEYWORDS.check, 'check ${1:condición} message "${2:mensaje}"'),
        item("flow", "keyword", "flujo de estados", KEYWORDS.flow, "flow ${1:estado} {\n  ${2:nuevo} -> ${3:siguiente}\n  $0\n}"),
        item("access", "keyword", "permisos por rol", KEYWORDS.access, "access {\n  read any\n  create ${1:rol}\n  update ${1:rol}\n  delete ${2:admin}\n}"),
        item("unique", "keyword", "único compuesto", "Combinación de campos que no puede repetirse: `unique (a, b)`.", "unique (${1:campo1}, ${2:campo2})"),
        item("no_overlap", "keyword", "sin solapes", KEYWORDS.no_overlap, "no_overlap ${1:inicio}, ${2:fin} per ${3:campo}"),
        item("max_count", "keyword", "máximo de registros", KEYWORDS.max_count, "max_count ${1:3} per ${2:campo}"),
        item("max_sum", "keyword", "máxima suma", KEYWORDS.max_sum, "max_sum ${1:monto}, ${2:1000} per ${3:campo}"),
      ];
    default:
      return [];
  }
}

/** Ayuda al pasar el cursor: { line, start, end, markdown } o null. */
function hoverAt(text, line, col) {
  const raw = (text.split(/\r?\n/)[line]) || "";
  const code = stripComment(raw);
  if (col > code.length) return null;
  const re = /[A-Za-z_]\w*/g;
  let m, found = null;
  while ((m = re.exec(code))) if (col >= m.index && col <= m.index + m[0].length) { found = { word: m[0], start: m.index, end: m.index + m[0].length }; break; }
  if (!found) return null;
  const before = code.slice(0, found.start);
  if ((before.match(/"/g) || []).length % 2 === 1) return null;                         // dentro de un texto
  const w = found.word;
  const wl = w.toLowerCase();
  const ctx = contextAt(text, line, found.start);
  const after = code.slice(found.end);
  const isCall = /^\s*\(/.test(after);
  const rng = { line, start: found.start, end: found.end };
  const models = scan(text);
  const cur = models.find((x) => line >= x.startLine && line <= x.endLine);
  const field = cur && cur.fields.find((f) => f.name === w);
  if (ctx.kind === "expr" && FUNCTIONS[w] && isCall) return { ...rng, markdown: `**${FUNCTIONS[w].sig}**\n\n${FUNCTIONS[w].doc}` };
  if (ctx.kind === "expr" && field) return { ...rng, markdown: fieldDoc(field) };
  if (TYPES[wl] && /:\s*$/.test(before)) return { ...rng, markdown: `**${wl}**\n\n${TYPES[wl]}` };
  if (ANNOTATIONS[w] && (ctx.kind === "annotation" || ctx.kind === "none" || ctx.kind === "modelline") && !(FUNCTIONS[w] && isCall && ctx.kind === "expr")) return { ...rng, markdown: `**${w}**\n\n${ANNOTATIONS[w].doc}` };
  if (KEYWORDS[w]) return { ...rng, markdown: `**${w}**\n\n${KEYWORDS[w]}` };
  const model = models.find((x) => x.name === w);
  if (model) return { ...rng, markdown: `**model ${model.name}**\n\n${model.fields.length} campo(s). Ruta REST: \`/api/…\` (plural en español del nombre).` };
  if (field) return { ...rng, markdown: fieldDoc(field) };
  return null;
}

function fieldDoc(f) {
  return `**${f.name}**: ${f.type}` + (f.computed ? `\n\nCampo calculado (no se guarda): \`${f.expr}\`` : "");
}

module.exports = { TYPES, ANNOTATIONS, FUNCTIONS, KEYWORDS, scan, contextAt, completions, hoverAt, stripComment, declaredRoles };
