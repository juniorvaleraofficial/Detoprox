// Detoprox — generadores a partir del AST: OpenAPI 3.0, cliente TypeScript y esquema para la UI.
#pragma once
#include <sstream>
#include <string>

#include "dtp.hpp"
#include "json.hpp"

namespace dpx {

inline std::string cap(std::string s) { if (!s.empty()) s[0] = (char)std::toupper((unsigned char)s[0]); return s; }

// Descripción legible de un flujo (OpenAPI, TypeScript).
inline std::string flowText(const Flow& fl) {
  std::string t = "Flujo de estados. Estado inicial: " + fl.initial + ". Transiciones: ";
  bool first = true;
  for (auto& st : fl.order) {
    const auto* nx = fl.from(st);
    if (!nx) continue;
    std::string l;
    for (auto& d : *nx) l += (l.empty() ? "" : ", ") + d;
    t += std::string(first ? "" : "; ") + st + " → " + l;
    first = false;
  }
  t += ".";
  std::string fin;
  for (auto& st : fl.order) if (!fl.from(st)) fin += (fin.empty() ? "" : ", ") + st;
  if (!fin.empty()) t += " Estados finales: " + fin + ".";
  for (auto& a : fl.actions) t += " Al entrar en '" + a.state + "': " + a.target + " = " + a.src + ".";
  for (auto& g : fl.guards) t += (g.from.empty() ? " Condición para '" + g.state + "': " : " Condición para '" + g.from + " -> " + g.state + "': ") + g.src + ".";
  return t;
}

inline Json fieldSchemaJson(const Field& f) {
  Json s = Json::obj();
  switch (f.type) {
    case Type::Int: s.set("type", Json::str("integer")); break;
    case Type::Decimal: s.set("type", Json::str("number")); break;
    case Type::Bool: s.set("type", Json::str("boolean")); break;
    case Type::Text: s.set("type", Json::str("string")); break;
    case Type::Date: s.set("type", Json::str("string")); s.set("format", Json::str("date")); break;
    case Type::DateTime: s.set("type", Json::str("string")); s.set("format", Json::str("date-time")); break;
    case Type::Enum: {
      s.set("type", Json::str("string"));
      Json e = Json::arr();
      for (auto& v : f.enumValues) e.push(Json::str(v));
      s.set("enum", std::move(e));
      break;
    }
    case Type::Ref: s.set("type", Json::str("integer")); s.set("description", Json::str("id de " + f.refModel)); break;
  }
  if (f.min) s.set("minimum", Json::num(*f.min));
  if (f.max) s.set("maximum", Json::num(*f.max));
  if (f.minlen) s.set("minLength", Json::num((double)*f.minlen));
  if (f.maxlen) s.set("maxLength", Json::num((double)*f.maxlen));
  if (f.defval) {
    if (f.type == Type::Text || f.type == Type::Date || f.type == Type::DateTime || f.type == Type::Enum) s.set("default", Json::str(*f.defval));
    else if (f.type == Type::Bool) s.set("default", Json::boolean(*f.defval == "true"));
    else s.set("default", Json::num(std::strtod(f.defval->c_str(), nullptr)));
  }
  return s;
}

// Esquema que consume la UI generada (/_schema).
inline Json schemaJson(const App& app, unsigned long long version) {
  Json j = Json::obj();
  j.set("app", Json::str(app.name));
  j.set("version", Json::num((double)version));
  { Json rs = Json::arr(); for (auto& r : app.roles) rs.push(Json::str(r)); j.set("roles", std::move(rs)); }
  Json ms = Json::arr();
  for (auto& m : app.models) {
    Json mj = Json::obj();
    mj.set("name", Json::str(m.name));
    mj.set("route", Json::str(m.route));
    mj.set("ownerField", m.ownerField.empty() ? Json::null() : Json::str(m.ownerField));
    Json fs = Json::arr();
    for (auto& f : m.fields) {
      Json fj = Json::obj();
      fj.set("name", Json::str(f.name));
      fj.set("type", Json::str(typeName(f.type)));
      fj.set("required", Json::boolean(f.required));
      fj.set("unique", Json::boolean(f.unique));
      if (f.owner) fj.set("owner", Json::boolean(true));
      if (f.computed) { fj.set("computed", Json::boolean(true)); fj.set("expr", Json::str(f.exprSrc)); }
      if (f.defval) { Json fs0 = fieldSchemaJson(f); fj.set("default", fs0.find("default") ? *fs0.find("default") : Json::null()); }
      if (f.type == Type::Enum) { Json vs = Json::arr(); for (auto& v : f.enumValues) vs.push(Json::str(v)); fj.set("values", std::move(vs)); }
      if (f.type == Type::Ref) {
        fj.set("ref", Json::str(f.refModel));
        fj.set("onDelete", Json::str(onDeleteName(f.onDelete)));
        if (const Model* t = app.findModel(f.refModel)) fj.set("refRoute", Json::str(t->route));
      }
      if (f.min) fj.set("min", Json::num(*f.min));
      if (f.max) fj.set("max", Json::num(*f.max));
      if (f.minlen) fj.set("minlen", Json::num((double)*f.minlen));
      if (f.maxlen) fj.set("maxlen", Json::num((double)*f.maxlen));
      fs.push(std::move(fj));
    }
    mj.set("fields", std::move(fs));
    {
      Json ch = Json::arr();
      for (auto& cm : app.models) {
        for (auto& cf : cm.fields) {
          if (cf.computed || cf.type != Type::Ref || cf.refModel != m.name) continue;
          Json c = Json::obj();
          c.set("model", Json::str(cm.name));
          c.set("route", Json::str(cm.route));
          c.set("field", Json::str(cf.name));
          c.set("onDelete", Json::str(onDeleteName(cf.onDelete)));
          ch.push(std::move(c));
        }
      }
      mj.set("children", std::move(ch));
    }
    Json fls = Json::arr();
    for (auto& fl : m.flows) {
      Json fj = Json::obj(), nx = Json::obj(), fin = Json::arr(), acts = Json::arr(), grds = Json::arr();
      fj.set("field", Json::str(fl.field));
      fj.set("initial", Json::str(fl.initial));
      for (auto& st : fl.order) {
        if (const auto* d = fl.from(st)) { Json arr = Json::arr(); for (auto& x : *d) arr.push(Json::str(x)); nx.set(st, std::move(arr)); }
        else fin.push(Json::str(st));
      }
      for (auto& a : fl.actions) {
        Json aj = Json::obj();
        aj.set("state", Json::str(a.state));
        aj.set("target", Json::str(a.target));
        aj.set("expr", Json::str(a.src));
        acts.push(std::move(aj));
      }
      for (auto& g : fl.guards) {
        Json gj = Json::obj();
        gj.set("from", g.from.empty() ? Json::null() : Json::str(g.from));
        gj.set("state", Json::str(g.state));
        gj.set("expr", Json::str(g.src));
        gj.set("message", Json::str(g.message));
        grds.push(std::move(gj));
      }
      fj.set("next", std::move(nx));
      fj.set("final", std::move(fin));
      fj.set("actions", std::move(acts));
      fj.set("guards", std::move(grds));
      fls.push(std::move(fj));
    }
    mj.set("flows", std::move(fls));
    {
      Json mrs = Json::arr();
      for (auto& mr : m.maxRules) {
        Json rj = Json::obj();
        rj.set("kind", Json::str(mr.isSum ? "max_sum" : "max_count"));
        rj.set("field", mr.field.empty() ? Json::null() : Json::str(mr.field));
        rj.set("limit", Json::num(mr.isSum ? mr.maxSum : (double)mr.maxCount));
        Json ps = Json::arr(); for (auto& p : mr.per) ps.push(Json::str(p)); rj.set("per", std::move(ps));
        rj.set("ignoreField", mr.ignoreField.empty() ? Json::null() : Json::str(mr.ignoreField));
        Json ivs = Json::arr(); for (auto& v : mr.ignoreValues) ivs.push(Json::str(v)); rj.set("ignoreValues", std::move(ivs));
        rj.set("message", Json::str(mr.message));
        mrs.push(std::move(rj));
      }
      mj.set("maxRules", std::move(mrs));
    }
    {
      Json ac = Json::obj(), acts = Json::obj(), own = Json::obj(), ent = Json::obj();
      ac.set("declared", Json::boolean(m.access.declared));
      for (auto& kv : m.access.actions) { Json a = Json::arr(); for (auto& r : kv.second) a.push(Json::str(r.name)); acts.set(kv.first, std::move(a)); }
      for (auto& kv : m.access.ownActions) { Json a = Json::arr(); for (auto& r : kv.second) a.push(Json::str(r.name)); own.set(kv.first, std::move(a)); }
      for (auto& kv : m.access.enter) { Json a = Json::arr(); for (auto& r : kv.second) a.push(Json::str(r.name)); ent.set(kv.first, std::move(a)); }
      ac.set("actions", std::move(acts));
      ac.set("own", std::move(own));
      ac.set("enter", std::move(ent));
      mj.set("access", std::move(ac));
    }
    ms.push(std::move(mj));
  }
  j.set("models", std::move(ms));
  return j;
}

inline Json schemaRef(const std::string& n) { Json r = Json::obj(); r.set("$ref", Json::str("#/components/schemas/" + n)); return r; }
inline Json jsonContent(Json schema) {
  Json c = Json::obj(), m = Json::obj(), a = Json::obj();
  a.set("schema", std::move(schema));
  m.set("application/json", std::move(a));
  c.set("content", std::move(m));
  return c;
}
inline Json response(const std::string& desc, Json schema) {
  Json r = jsonContent(std::move(schema));
  r.set("description", Json::str(desc));
  return r;
}
inline Json param(const std::string& name, const std::string& in, const std::string& type, const std::string& desc, bool req = false) {
  Json p = Json::obj(), s = Json::obj();
  p.set("name", Json::str(name));
  p.set("in", Json::str(in));
  p.set("required", Json::boolean(req));
  p.set("description", Json::str(desc));
  s.set("type", Json::str(type));
  p.set("schema", std::move(s));
  return p;
}

inline std::string openapiJson(const App& app, const std::string& version) {
  Json doc = Json::obj();
  doc.set("openapi", Json::str("3.0.3"));
  Json info = Json::obj();
  info.set("title", Json::str(app.name + " API"));
  info.set("version", Json::str(version));
  info.set("description", Json::str("Generado automáticamente por Detoprox desde el archivo .dpx"));
  doc.set("info", std::move(info));
  Json servers = Json::arr(), srv = Json::obj();
  srv.set("url", Json::str("/"));
  servers.push(std::move(srv));
  doc.set("servers", std::move(servers));

  Json paths = Json::obj(), schemas = Json::obj();
  {
    Json e = Json::obj(), props = Json::obj(), inner = Json::obj();
    e.set("type", Json::str("object"));
    inner.set("type", Json::str("object"));
    Json ip = Json::obj();
    ip.set("code", [] { Json s = Json::obj(); s.set("type", Json::str("string")); return s; }());
    ip.set("message", [] { Json s = Json::obj(); s.set("type", Json::str("string")); return s; }());
    ip.set("details", [] { Json s = Json::obj(); s.set("type", Json::str("array")); Json it = Json::obj(); it.set("type", Json::str("object")); s.set("items", std::move(it)); return s; }());
    inner.set("properties", std::move(ip));
    props.set("error", std::move(inner));
    e.set("properties", std::move(props));
    schemas.set("Error", std::move(e));
    Json sm = Json::obj(), sp = Json::obj(), nstr = Json::obj(), arr = Json::obj(), items = Json::obj(), tot = Json::obj();
    nstr.set("type", Json::str("string"));
    nstr.set("nullable", Json::boolean(true));
    items.set("type", Json::str("object"));
    arr.set("type", Json::str("array"));
    arr.set("items", std::move(items));
    tot.set("type", Json::str("object"));
    sp.set("group", nstr);
    sp.set("by", nstr);
    sp.set("rows", std::move(arr));
    sp.set("total", std::move(tot));
    sm.set("type", Json::str("object"));
    sm.set("properties", std::move(sp));
    schemas.set("Summary", std::move(sm));
  }
  for (auto& m : app.models) {
    Json full = Json::obj(), in = Json::obj(), fp = Json::obj(), ip = Json::obj(), req = Json::arr();
    Json idp = Json::obj();
    idp.set("type", Json::str("integer"));
    idp.set("readOnly", Json::boolean(true));
    fp.set("id", std::move(idp));
    for (auto& f : m.fields) {
      if (f.computed) {  // solo lectura: aparece en la respuesta pero no en la entrada
        Json cs = fieldSchemaJson(f);
        cs.set("readOnly", Json::boolean(true));
        cs.set("nullable", Json::boolean(true));
        cs.set("description", Json::str("Calculado: " + f.exprSrc));
        fp.set(f.name, std::move(cs));
        continue;
      }
      Json fsch = fieldSchemaJson(f);
      if (const Flow* fl = m.flowOf(f.name)) fsch.set("description", Json::str(flowText(*fl)));
      if (f.owner) fsch.set("description", Json::str("Propietario del registro (se asigna automáticamente al usuario de la sesión)"));
      fp.set(f.name, fsch);
      ip.set(f.name, std::move(fsch));
      if (f.required && !f.defval && !f.owner) req.push(Json::str(f.name));
    }
    if (!m.checks.empty()) {
      std::string d = "Reglas de validación (422 si no se cumplen): ";
      for (size_t i = 0; i < m.checks.size(); i++) d += (i ? "; " : "") + m.checks[i].src;
      in.set("description", Json::str(d));
    }
    full.set("type", Json::str("object"));
    full.set("properties", std::move(fp));
    in.set("type", Json::str("object"));
    in.set("properties", std::move(ip));
    if (!req.a.empty()) in.set("required", std::move(req));
    schemas.set(m.name, std::move(full));
    schemas.set(m.name + "Input", std::move(in));

    Json page = Json::obj(), pp = Json::obj(), data = Json::obj();
    data.set("type", Json::str("array"));
    data.set("items", schemaRef(m.name));
    pp.set("data", std::move(data));
    for (const char* k : {"total", "limit", "offset"}) { Json s = Json::obj(); s.set("type", Json::str("integer")); pp.set(k, std::move(s)); }
    page.set("type", Json::str("object"));
    page.set("properties", std::move(pp));
    schemas.set(m.name + "List", std::move(page));

    std::string base = "/api/" + m.route;
    Json coll = Json::obj(), item = Json::obj();
    {
      Json get = Json::obj(), params = Json::arr(), resp = Json::obj();
      get.set("summary", Json::str("Listar " + m.route));
      get.set("tags", [&] { Json t = Json::arr(); t.push(Json::str(m.name)); return t; }());
      params.push(param("limit", "query", "integer", "Máximo de resultados (1–200, por defecto 20)"));
      params.push(param("offset", "query", "integer", "Resultados a saltar"));
      params.push(param("search", "query", "string", "Busca en todos los campos de texto"));
      params.push(param("order", "query", "string", "Campo de orden; prefija con '-' para descendente (p.ej. -id)"));
      params.push(param("format", "query", "string", "json (por defecto) o csv: descarga todo el resultado filtrado como CSV (hasta 100000 filas)"));
      for (auto& f : m.fields) {
        const char* t = (f.type == Type::Int || f.type == Type::Ref) ? "integer" : f.type == Type::Decimal ? "number" : f.type == Type::Bool ? "boolean" : "string";
        std::string extra = f.computed ? " (campo calculado)" : "";
        params.push(param(f.name, "query", t, "Filtra por igualdad exacta" + extra));
        if (f.type == Type::Int || f.type == Type::Decimal || f.type == Type::Date || f.type == Type::DateTime) {
          params.push(param(f.name + "_gte", "query", t, "Mayor o igual que" + extra));
          params.push(param(f.name + "_lte", "query", t, "Menor o igual que" + extra));
        }
      }
      get.set("parameters", std::move(params));
      resp.set("200", response("OK", schemaRef(m.name + "List")));
      resp.set("400", response("Parámetros inválidos", schemaRef("Error")));
      get.set("responses", std::move(resp));
      coll.set("get", std::move(get));

      Json post = Json::obj(), body = jsonContent(schemaRef(m.name + "Input")), r2 = Json::obj();
      body.set("required", Json::boolean(true));
      post.set("summary", Json::str("Crear " + m.name));
      post.set("tags", [&] { Json t = Json::arr(); t.push(Json::str(m.name)); return t; }());
      post.set("requestBody", std::move(body));
      r2.set("201", response("Creado", schemaRef(m.name)));
      r2.set("409", response("Valor duplicado (campo unique)", schemaRef("Error")));
      r2.set("422", response("Validación fallida", schemaRef("Error")));
      post.set("responses", std::move(r2));
      coll.set("post", std::move(post));
    }
    {
      Json idp = param("id", "path", "integer", "Identificador", true);
      auto mk = [&](const char* sum, Json resp) {
        Json op = Json::obj(), params = Json::arr();
        params.push(idp);
        op.set("summary", Json::str(std::string(sum) + " " + m.name));
        op.set("tags", [&] { Json t = Json::arr(); t.push(Json::str(m.name)); return t; }());
        op.set("parameters", std::move(params));
        op.set("responses", std::move(resp));
        return op;
      };
      Json r1 = Json::obj();
      r1.set("200", response("OK", schemaRef(m.name)));
      r1.set("404", response("No existe", schemaRef("Error")));
      item.set("get", mk("Obtener", std::move(r1)));
      Json put = mk("Actualizar", [&] {
        Json r = Json::obj();
        r.set("200", response("Actualizado", schemaRef(m.name)));
        r.set("404", response("No existe", schemaRef("Error")));
        r.set("409", response("Valor duplicado", schemaRef("Error")));
        r.set("422", response("Validación fallida", schemaRef("Error")));
        return r;
      }());
      Json body = jsonContent(schemaRef(m.name + "Input"));
      body.set("required", Json::boolean(true));
      body.set("description", Json::str("Solo se actualizan los campos enviados"));
      put.set("requestBody", std::move(body));
      item.set("put", std::move(put));
      Json r3 = Json::obj(), nc = Json::obj();
      nc.set("description", Json::str("Eliminado"));
      r3.set("204", std::move(nc));
      r3.set("404", response("No existe", schemaRef("Error")));
      item.set("delete", mk("Eliminar", std::move(r3)));
    }
    {
      Json imp = Json::obj(), post = Json::obj(), rb = Json::obj(), cont = Json::obj(), tc = Json::obj(), sc = Json::obj(), r = Json::obj();
      sc.set("type", Json::str("string"));
      tc.set("schema", std::move(sc));
      cont.set("text/csv", std::move(tc));
      rb.set("required", Json::boolean(true));
      rb.set("description", Json::str("CSV con encabezado (nombres de campo). La columna id se ignora. Todo o nada: si una fila falla no se importa ninguna. Máximo 5000 filas."));
      rb.set("content", std::move(cont));
      post.set("summary", Json::str("Importar " + m.route + " desde CSV"));
      post.set("tags", [&] { Json t = Json::arr(); t.push(Json::str(m.name)); return t; }());
      post.set("requestBody", std::move(rb));
      Json ins = Json::obj(), ip = Json::obj(), n = Json::obj();
      n.set("type", Json::str("integer"));
      ip.set("inserted", std::move(n));
      ins.set("type", Json::str("object"));
      ins.set("properties", std::move(ip));
      r.set("201", response("Importado", std::move(ins)));
      r.set("422", response("Errores por fila; no se importó nada", schemaRef("Error")));
      post.set("responses", std::move(r));
      imp.set("post", std::move(post));
      paths.set(base + "/import", std::move(imp));
    }
    {
      Json sm = Json::obj(), get = Json::obj(), params = Json::arr(), resp = Json::obj();
      get.set("summary", Json::str("Resumen de " + m.route + ": totales y agrupación"));
      get.set("description", Json::str("Recuento y agregados con o sin agrupar. Acepta los mismos filtros y la misma búsqueda que el listado, incluidos campos calculados."));
      get.set("tags", [&] { Json t = Json::arr(); t.push(Json::str(m.name)); return t; }());
      params.push(param("group", "query", "string", "Campo por el que agrupar; en date/datetime admite :day, :month o :year (p. ej. creado:month)"));
      params.push(param("sum", "query", "string", "Campos numéricos a sumar, separados por comas"));
      params.push(param("avg", "query", "string", "Campos numéricos cuyo promedio se calcula"));
      params.push(param("min", "query", "string", "Campos numéricos o de fecha cuyo mínimo se calcula"));
      params.push(param("max", "query", "string", "Campos numéricos o de fecha cuyo máximo se calcula"));
      params.push(param("order", "query", "string", "group, count o una métrica pedida (p. ej. sum_total); prefija con '-' para descendente"));
      params.push(param("limit", "query", "integer", "Máximo de grupos (1–1000, por defecto 100)"));
      params.push(param("search", "query", "string", "Busca en todos los campos de texto"));
      get.set("parameters", std::move(params));
      resp.set("200", response("OK", schemaRef("Summary")));
      resp.set("400", response("Parámetros inválidos", schemaRef("Error")));
      get.set("responses", std::move(resp));
      sm.set("get", std::move(get));
      paths.set(base + "/summary", std::move(sm));
    }
    paths.set(base, std::move(coll));
    paths.set(base + "/{id}", std::move(item));
    // Rutas anidadas: GET /api/<padre>/{id}/<hijo>[?via=<campo>]
    std::set<std::string> childRoutes;
    for (auto& cm : app.models) {
      for (auto& cf : cm.fields) {
        if (cf.computed || cf.type != Type::Ref || cf.refModel != m.name) continue;
        if (!childRoutes.insert(cm.route).second) continue;
        Json rel = Json::obj(), get = Json::obj(), ps = Json::arr(), rr = Json::obj();
        get.set("summary", Json::str("Listar " + cm.route + " de " + m.name));
        get.set("tags", [&] { Json t = Json::arr(); t.push(Json::str(m.name)); return t; }());
        ps.push(param("id", "path", "integer", "Id de " + m.name, true));
        ps.push(param("via", "query", "string", "Campo de referencia (si hay varios apuntando a " + m.name + ")"));
        ps.push(param("limit", "query", "integer", "Máximo de resultados (1–200, por defecto 20)"));
        ps.push(param("offset", "query", "integer", "Resultados a saltar"));
        ps.push(param("search", "query", "string", "Busca en los campos de texto"));
        ps.push(param("order", "query", "string", "Campo de orden; prefija con '-' para descendente"));
        get.set("parameters", std::move(ps));
        rr.set("200", response("OK", schemaRef(cm.name + "List")));
        rr.set("404", response("No existe", schemaRef("Error")));
        get.set("responses", std::move(rr));
        rel.set("get", std::move(get));
        paths.set(base + "/{id}/" + cm.route, std::move(rel));
      }
    }
  }
  for (auto& m : app.models) {  // x-roles: quién puede usar cada operación (además de admin)
    if (!m.access.declared) continue;
    auto rolesFor = [&](const std::string& action) {
      Json a = Json::arr();
      auto it = m.access.actions.find(action);
      if (it != m.access.actions.end()) for (auto& r : it->second) a.push(Json::str(r.name));
      auto oit = m.access.ownActions.find(action);
      if (oit != m.access.ownActions.end()) for (auto& r : oit->second) a.push(Json::str(r.name + " (own)"));
      if (a.a.empty() || a.a[0].s != "any") a.push(Json::str("admin"));
      return a;
    };
    struct Op { std::string path, method, action; };
    std::string base = "/api/" + m.route;
    for (auto& op : std::vector<Op>{{base, "get", "read"}, {base + "/summary", "get", "read"}, {base, "post", "create"}, {base + "/import", "post", "create"},
                                    {base + "/{id}", "get", "read"}, {base + "/{id}", "put", "update"}, {base + "/{id}", "delete", "delete"}})
      if (Json* pj = paths.findMut(op.path)) if (Json* oj = pj->findMut(op.method)) oj->set("x-roles", rolesFor(op.action));
  }
  doc.set("paths", std::move(paths));
  Json comps = Json::obj();
  comps.set("schemas", std::move(schemas));
  {  // autenticación opcional: solo se exige si el servidor se inició con --token / DPX_TOKEN
    Json ss = Json::obj(), bearer = Json::obj();
    bearer.set("type", Json::str("http"));
    bearer.set("scheme", Json::str("bearer"));
    bearer.set("description", Json::str("Solo si el servidor se inició con --token o DPX_TOKEN"));
    ss.set("bearerAuth", std::move(bearer));
    comps.set("securitySchemes", std::move(ss));
    Json sec = Json::arr(), req = Json::obj(), none = Json::obj(), ba = Json::arr();
    req.set("bearerAuth", std::move(ba));
    sec.push(std::move(req));
    sec.push(std::move(none));
    doc.set("security", std::move(sec));
  }
  doc.set("components", std::move(comps));
  return doc.dump();
}

inline std::string tsType(const Field& f) {
  switch (f.type) {
    case Type::Int: case Type::Decimal: case Type::Ref: return "number";
    case Type::Bool: return "boolean";
    case Type::Text: case Type::Date: case Type::DateTime: return "string";
    case Type::Enum: {
      std::string u;
      for (auto& v : f.enumValues) u += (u.empty() ? "" : " | ") + Json::str(v).dump();
      return u.empty() ? "string" : "(" + u + ")";
    }
  }
  return "any";
}

inline std::string tsClient(const App& app, const std::string& version) {
  std::ostringstream o;
  o << "// Cliente TypeScript de \"" << app.name << "\" — generado por Detoprox " << version << ". No editar a mano.\n"
    << "// Regenerar con: dpx ts tu_archivo.dpx -o client.ts\n\n";
  for (auto& m : app.models) {
    o << "export interface " << m.name << " {\n  id: number;\n";
    for (auto& f : m.fields) {
      if (const Flow* fl = m.flowOf(f.name)) o << "  /** " << flowText(*fl) << " */\n";
      o << "  " << f.name << ": " << tsType(f) << (f.required && !f.computed ? "" : " | null") << ";" << (f.computed ? "  // calculado: " + f.exprSrc : f.owner ? "  // propietario (owner)" : "") << "\n";
    }
    o << "}\n\nexport interface " << m.name << "Input {\n";
    for (auto& f : m.fields) {
      if (f.computed) continue;
      if (const Flow* fl = m.flowOf(f.name)) o << "  /** " << flowText(*fl) << " */\n";
      o << "  " << f.name << (f.required && !f.defval && !f.owner ? "" : "?") << ": " << tsType(f) << (f.required ? "" : " | null") << ";\n";
    }
    o << "}\n\n";
    if (!m.flows.empty()) {  // transiciones permitidas, para pintar botones o validar en el cliente
      o << "export const " << m.name << "Flows = {\n";
      for (auto& fl : m.flows) {
        o << "  " << fl.field << ": {\n    initial: " << Json::str(fl.initial).dump() << ",\n    next: {";
        bool firstSt = true;
        for (auto& st : fl.order) {
          const auto* d = fl.from(st);
          if (!d) continue;
          o << (firstSt ? "\n" : ",\n") << "      " << Json::str(st).dump() << ": [";
          for (size_t i = 0; i < d->size(); i++) o << (i ? ", " : "") << Json::str((*d)[i]).dump();
          o << "]";
          firstSt = false;
        }
        o << "\n    } as Record<string, string[]>,\n  },\n";
      }
      o << "};\n\n";
    }
  }
  o << R"TS(export interface ListParams {
  limit?: number;
  offset?: number;
  search?: string;
  /** Campo de orden; prefija con "-" para descendente. */
  order?: string;
  [filter: string]: string | number | boolean | undefined;
}

export interface Page<T> {
  data: T[];
  total: number;
  limit: number;
  offset: number;
}

/** Quién eres y qué puedes hacer (GET /_me). Con roles, `can[ruta]` indica los permisos por acción. */
export interface Me {
  auth: boolean;
  name: string | null;
  role: string | null;
  super: boolean;
  can: Record<string, { read: boolean; create: boolean; update: boolean; delete: boolean; denyEnter: string[]; ownerField?: string | null; ownOnly?: string[] }>;
}

export interface SummaryParams {
  /** Campo por el que agrupar; en date/datetime admite ":day", ":month" o ":year" (p. ej. "creado:month"). */
  group?: string;
  /** Listas de campos separadas por comas: suma y promedio (numéricos); mínimo y máximo (numéricos o de fecha). */
  sum?: string;
  avg?: string;
  min?: string;
  max?: string;
  /** "group", "count" o una métrica pedida (p. ej. "sum_total"); prefija con "-" para descendente. */
  order?: string;
  limit?: number;
  search?: string;
  /** También acepta los filtros del listado (campo=valor, campo_gte, campo_lte). */
  [filter: string]: string | number | boolean | undefined;
}

export interface Summary {
  group: string | null;
  by: "day" | "month" | "year" | null;
  /** Una fila por grupo con `count` y las métricas pedidas (p. ej. `sum_total`). Sin `group`, una sola fila. */
  rows: Record<string, any>[];
  /** Totales de todo lo filtrado, sin agrupar. */
  total: Record<string, any>;
}

export class DetoproxError extends Error {
  status: number;
  code: string;
  details: any[];
  constructor(status: number, code: string, message: string, details: any[]) {
    super(message);
    this.name = "DetoproxError";
    this.status = status;
    this.code = code;
    this.details = details;
  }
}

export class Resource<T, I> {
  client: DetoproxClient;
  path: string;
  constructor(client: DetoproxClient, path: string) {
    this.client = client;
    this.path = path;
  }
  buildQuery(params: Record<string, any>): string {
    return Object.entries(params)
      .filter(([, v]) => v !== undefined)
      .map(([k, v]) => encodeURIComponent(k) + "=" + encodeURIComponent(String(v)))
      .join("&");
  }
  list(params: ListParams = {}): Promise<Page<T>> {
    const qs = this.buildQuery(params);
    return this.client.request<Page<T>>("GET", this.path + (qs ? "?" + qs : ""));
  }
  /** Lista registros relacionados (GET /api/<padre>/<id>/<hijo>[?via=<campo>]). */
  listRelated<C = any>(id: number, childRoute: string, params: ListParams = {}): Promise<Page<C>> {
    const qs = this.buildQuery(params);
    return this.client.request<Page<C>>("GET", this.path + "/" + id + "/" + childRoute + (qs ? "?" + qs : ""));
  }
  /** Totales y agrupación: p. ej. summary({ group: "estado", sum: "total" }). */
  summary(params: SummaryParams = {}): Promise<Summary> {
    const qs = this.buildQuery(params);
    return this.client.request<Summary>("GET", this.path + "/summary" + (qs ? "?" + qs : ""));
  }
  /** URL de descarga CSV (respeta búsqueda, orden y filtros). */
  csvUrl(params: ListParams = {}): string {
    const qs = this.buildQuery({ ...params, format: "csv" });
    return this.client.baseUrl + this.path + "?" + qs;
  }
  /** Descarga el CSV (con token si el cliente lo tiene) y devuelve su texto. */
  exportCsv(params: ListParams = {}): Promise<string> {
    return this.client.requestText(this.path + "?" + this.buildQuery({ ...params, format: "csv" }));
  }
  /** Importa un CSV con encabezado. Todo o nada: si una fila falla no se importa ninguna. */
  importCsv(csv: string): Promise<{ inserted: number }> {
    return this.client.request<{ inserted: number }>("POST", this.path + "/import", csv, "text/csv");
  }
  get(id: number): Promise<T> {
    return this.client.request<T>("GET", this.path + "/" + id);
  }
  create(input: I): Promise<T> {
    return this.client.request<T>("POST", this.path, input);
  }
  update(id: number, input: Partial<I>): Promise<T> {
    return this.client.request<T>("PUT", this.path + "/" + id, input);
  }
  remove(id: number): Promise<void> {
    return this.client.request<void>("DELETE", this.path + "/" + id);
  }
}

export interface ClientOptions {
  /** Token Bearer, si el servidor se inició con --token o DPX_TOKEN. */
  token?: string;
}

export class DetoproxClient {
  baseUrl: string;
  token: string;
)TS";
  for (auto& m : app.models) o << "  " << m.route << ": Resource<" << m.name << ", " << m.name << "Input>;\n";
  o << R"TS(
  constructor(baseUrl: string = "", options: ClientOptions = {}) {
    this.baseUrl = baseUrl.replace(/\/+$/, "");
    this.token = options.token || "";
)TS";
  for (auto& m : app.models) o << "    this." << m.route << " = new Resource<" << m.name << ", " << m.name << "Input>(this, \"/api/" << m.route << "\");\n";
  o << R"TS(  }

  authHeaders(extra: Record<string, string> = {}): Record<string, string> {
    const h: Record<string, string> = { ...extra };
    if (this.token) h["Authorization"] = "Bearer " + this.token;
    return h;
  }

  async requestText(path: string): Promise<string> {
    const res = await fetch(this.baseUrl + path, { headers: this.authHeaders() });
    const text = await res.text();
    if (!res.ok) {
      let e: any = {};
      try { e = JSON.parse(text).error || {}; } catch { /* no JSON */ }
      throw new DetoproxError(res.status, e.code || "http_" + res.status, e.message || res.statusText, e.details || []);
    }
    return text;
  }

  me(): Promise<Me> {
    return this.request<Me>("GET", "/_me");
  }

  /** Inicia sesión con usuario y contraseña y guarda el token de sesión en el cliente. */
  async login(user: string, password: string): Promise<{ token: string; expires: number; name: string; role: string }> {
    const res = await this.request<{ token: string; expires: number; name: string; role: string }>("POST", "/_login", { user, password });
    this.token = res.token;
    return res;
  }

  /** Cierra la sesión actual y limpia el token local. */
  async logout(): Promise<void> {
    try { await this.request<void>("POST", "/_logout"); }
    finally { this.token = ""; }
  }

  /** Cambia la contraseña del usuario actual y renueva el token de sesión. */
  async changePassword(currentPassword: string, newPassword: string): Promise<{ token: string; expires: number; name: string; role: string }> {
    const res = await this.request<{ token: string; expires: number; name: string; role: string }>("POST", "/_password", { currentPassword, newPassword });
    this.token = res.token;
    return res;
  }

  /** Consulta el registro persistente de auditoría (solo admin cuando hay autenticación). */
  audit(params: { limit?: number; offset?: number; actor?: string; action?: string; resource?: string } = {}): Promise<Page<{ id: number; ts: string; actor: string; role: string; ip: string; action: string; resource: string; record_id: number | null; detail: string }>> {
    const qs = Object.entries(params)
      .filter(([, v]) => v !== undefined)
      .map(([k, v]) => encodeURIComponent(k) + "=" + encodeURIComponent(String(v)))
      .join("&");
    return this.request("GET", "/api/_audit" + (qs ? "?" + qs : ""));
  }

  async request<T = any>(method: string, path: string, body?: any, contentType?: string): Promise<T> {
    const res = await fetch(this.baseUrl + path, {
      method,
      headers: this.authHeaders(body === undefined ? {} : { "Content-Type": contentType || "application/json" }),
      body: body === undefined ? undefined : contentType ? String(body) : JSON.stringify(body),
    });
    if (res.status === 204) return undefined as T;
    const text = await res.text();
    let data: any = undefined;
    try { data = text ? JSON.parse(text) : undefined; } catch { /* respuesta no JSON */ }
    if (!res.ok) {
      const e = data && data.error ? data.error : {};
      throw new DetoproxError(res.status, e.code || "http_" + res.status, e.message || res.statusText, e.details || []);
    }
    return data as T;
  }
}
)TS";
  return o.str();
}

}  // namespace dpx
