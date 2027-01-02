#!/usr/bin/env python3
"""Prueba de extremo a extremo: levanta `dpx run`, hace CRUD real y ataques básicos."""
import concurrent.futures as cf, csv, hashlib, io, json, os, re, sqlite3, urllib.parse, shutil, socket, subprocess, sys, tempfile, time, urllib.request, urllib.error

DPX = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "build/dpx")
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
tmp = tempfile.mkdtemp()
dtp = os.path.join(tmp, "app.dpx")
shutil.copy(os.path.join(ROOT, "examples", "inventario.dpx"), dtp)

s = socket.socket(); s.bind(("127.0.0.1", 0)); PORT = s.getsockname()[1]; s.close()
BASE = f"http://127.0.0.1:{PORT}"
proc = subprocess.Popen([DPX, "run", dtp, "--port", str(PORT), "--db", os.path.join(tmp, "t.db")],
                        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
passed = failed = 0
extra = []

def req(method, path, body=None, raw=None, headers=None):
    data = raw if raw is not None else (json.dumps(body).encode() if body is not None else None)
    h = dict(headers or {})
    if data is not None and "Content-Type" not in h: h["Content-Type"] = "application/json"
    r = urllib.request.Request(BASE + path, data=data, method=method, headers=h)
    try:
        with urllib.request.urlopen(r, timeout=5) as resp:
            t = resp.read().decode(); return resp.status, (json.loads(t) if t and "json" in resp.headers.get("Content-Type", "") else t), resp.headers
    except urllib.error.HTTPError as e:
        t = e.read().decode()
        try: return e.code, json.loads(t), e.headers
        except Exception: return e.code, t, e.headers

def check(name, cond, extra=""):
    global passed, failed
    if cond: passed += 1; print(f"  ok   {name}")
    else: failed += 1; print(f"  FAIL {name} {extra}")

try:
    for _ in range(50):
        try: urllib.request.urlopen(BASE + "/health", timeout=1); break
        except Exception: time.sleep(0.1)
    else: raise SystemExit("el servidor no arrancó:\n" + proc.stderr.read())

    c, b, h = req("GET", "/health"); check("health", c == 200 and b["status"] == "ok")
    c, b, h = req("GET", "/"); check("UI en /", c == 200 and "<title>Detoprox" in b and "text/html" in h["Content-Type"])
    c, b, h = req("GET", "/docs"); check("docs en /docs", c == 200 and "openapi.json" in b)
    c, spec, h = req("GET", "/openapi.json")
    check("openapi 3.0 con rutas de ambos modelos", c == 200 and spec["openapi"].startswith("3.0") and "/api/productos/{id}" in spec["paths"] and "/api/proveedores" in spec["paths"])
    c, ts, h = req("GET", "/client.ts"); check("client.ts generado", c == 200 and "export interface Producto" in ts and "class DetoproxClient" in ts)

    # CRUD feliz
    c, p, h = req("POST", "/api/productos", {"nombre": "Café molido", "precio": 12.5, "sku": "CAF-1"})
    check("POST 201 con defaults", c == 201 and p["id"] == 1 and p["stock"] == 0 and p["activo"] is True and p["precio"] == 12.5, str(p))
    check("POST devuelve Location", h["Location"] == "/api/productos/1")
    for i in range(2, 26):
        req("POST", "/api/productos", {"nombre": f"Item {i:02d}", "precio": i, "activo": i % 2 == 0, "sku": f"S{i}"})
    c, page, _ = req("GET", "/api/productos?limit=10&offset=10&order=-id")
    check("paginación + orden desc", c == 200 and page["total"] == 25 and len(page["data"]) == 10 and page["data"][0]["id"] == 15 and page["limit"] == 10 and page["offset"] == 10, str(page)[:200])
    c, page, _ = req("GET", "/api/productos?search=caf%C3%A9")
    check("búsqueda (UTF-8, case-insensitive ASCII)", c == 200 and page["total"] == 1 and page["data"][0]["nombre"] == "Café molido", str(page)[:200])
    c, page, _ = req("GET", "/api/productos?activo=true&limit=200")
    check("filtro por bool", c == 200 and page["total"] == 13 and all(x["activo"] for x in page["data"]), str(page["total"]))
    c, page, _ = req("GET", "/api/productos?precio=12.5"); check("filtro por decimal", c == 200 and page["total"] == 1)
    c, g, _ = req("GET", "/api/productos/1"); check("GET por id", c == 200 and g["sku"] == "CAF-1")
    c, u, _ = req("PUT", "/api/productos/1", {"precio": 15, "stock": 7})
    check("PUT parcial conserva el resto", c == 200 and u["precio"] == 15 and u["stock"] == 7 and u["nombre"] == "Café molido", str(u))
    c, u, _ = req("PUT", "/api/productos/1", {"sku": None}); check("PUT null en campo opcional", c == 200 and u["sku"] is None)
    c, _, _ = req("DELETE", "/api/productos/2"); check("DELETE 204", c == 204)
    c, _, _ = req("GET", "/api/productos/2"); check("GET tras borrar 404", c == 404)
    c, _, _ = req("DELETE", "/api/productos/2"); check("DELETE repetido 404", c == 404)
    c, _, _ = req("PUT", "/api/productos/999", {"stock": 1}); check("PUT inexistente 404", c == 404)

    # validación
    c, e, _ = req("POST", "/api/productos", {"nombre": "x", "precio": -1, "stock": 1.5, "foo": 1, "activo": "si"})
    f = {d["field"] for d in e["error"]["details"]} if c == 422 else set()
    check("422 con detalle por campo", c == 422 and f == {"nombre", "precio", "stock", "foo", "activo"}, str(e))
    c, e, _ = req("POST", "/api/productos", {"nombre": "Sin precio"}); check("required faltante 422", c == 422 and e["error"]["details"][0]["field"] == "precio")
    c, e, _ = req("POST", "/api/productos", {"nombre": "Ok", "precio": 1, "id": 99}); check("no se puede fijar id", c == 422)
    c, e, _ = req("POST", "/api/productos", {"nombre": "Duplicado", "precio": 1, "sku": "CAF-2"})
    c2, e2, _ = req("POST", "/api/productos", {"nombre": "Duplicado2", "precio": 1, "sku": "CAF-2"})
    check("unique → 409", c == 201 and c2 == 409 and e2["error"]["code"] == "conflict", str(e2))
    c, e, _ = req("POST", "/api/productos", raw=b"{no es json"); check("JSON roto → 400", c == 400 and e["error"]["code"] == "invalid_json")
    c, e, _ = req("POST", "/api/productos", raw=b"[1,2]"); check("JSON no-objeto → 422", c == 422)
    c, e, _ = req("POST", "/api/productos", raw=b"\xff\xfe"); check("UTF-8 inválido → 400", c == 400)

    # robustez / seguridad
    c, e, _ = req("GET", "/api/productos?search=" + urllib.parse.quote("'; DROP TABLE productos; --") if False else "/api/productos?search=%27%3B%20DROP%20TABLE%20productos%3B%20--")
    c2, p2, _ = req("GET", "/api/productos?limit=1")
    check("inyección SQL en search no hace nada", c == 200 and c2 == 200 and p2["total"] > 20)
    c, e, _ = req("GET", "/api/productos?order=id%3B%20DROP%20TABLE%20productos"); check("order fuera de lista blanca → 400", c == 400)
    c, e, _ = req("GET", "/api/productos?search=%25"); check("comodín % se trata como literal", c == 200 and e["total"] == 0)
    c, e, _ = req("GET", "/api/productos?limit=0"); check("limit=0 → 400", c == 400)
    c, e, _ = req("GET", "/api/productos?limit=9999"); check("limit se limita a 200", c == 200 and e["limit"] == 200)
    c, e, _ = req("GET", "/api/productos/abc"); check("id no numérico → 400", c == 400)
    c, e, _ = req("GET", "/api/productos/1/extra"); check("ruta extra → 404/400", c in (400, 404))
    c, e, _ = req("GET", "/api/nada"); check("recurso inexistente 404 JSON", c == 404 and e["error"]["code"] == "not_found")
    c, e, h = req("PATCH", "/api/productos/1", {}); check("método no soportado 405", c == 405)
    c, _, h = req("OPTIONS", "/api/productos"); check("OPTIONS/CORS", c == 204 and h["Access-Control-Allow-Origin"] == "*")
    c, e, _ = req("POST", "/api/productos", raw=b"{" + b"\"nombre\":\"a\"," * 100000 + b"}"); check("cuerpo >1MiB → 413", c == 413)
    s = socket.create_connection(("127.0.0.1", PORT)); s.sendall(b"GARBAGE\r\n\r\n"); r = s.recv(200); s.close(); check("petición basura → 400", b"400" in r)
    s = socket.create_connection(("127.0.0.1", PORT)); s.sendall(b"GET /" + b"A" * 20000 + b" HTTP/1.1\r\n\r\n"); r = s.recv(200); s.close(); check("cabecera enorme → 431", b"431" in r)
    s = socket.create_connection(("127.0.0.1", PORT)); s.sendall(b"POST /api/productos HTTP/1.1\r\nContent-Length: 10\r\n\r\nabc"); s.shutdown(socket.SHUT_WR); r = s.recv(300); s.close(); check("cuerpo truncado → 408 sin colgarse", b"408" in r)
    c, _, _ = req("GET", "/health"); check("el servidor sigue vivo tras los ataques", c == 200)

    # concurrencia
    import concurrent.futures as cf
    def mk(i): return req("POST", "/api/proveedores", {"nombre": f"P{i}", "email": f"p{i}@x.com"})[0]
    with cf.ThreadPoolExecutor(16) as ex: codes = list(ex.map(mk, range(60)))
    c, pg, _ = req("GET", "/api/proveedores?limit=1")
    check("60 inserts concurrentes sin errores", codes.count(201) == 60 and pg["total"] == 60, str(set(codes)))

    # recarga en vivo + migración aditiva
    c, st, _ = req("GET", "/_status"); v0 = st["version"]
    time.sleep(1.1)
    with open(dtp, "a") as f: f.write("\nmodel Categoria {\n  nombre: text required\n}\n")
    src = open(dtp).read().replace("  stock:  int default 0 min(0)\n", "  stock:  int default 0 min(0)\n  marca:  text\n")
    open(dtp, "w").write(src)
    for _ in range(30):
        c, st, _ = req("GET", "/_status")
        if st["version"] > v0: break
        time.sleep(0.2)
    check("recarga en vivo sube la versión", st["version"] > v0 and st["error"] is None, str(st))
    c, p, _ = req("PUT", "/api/productos/1", {"marca": "Dominicana"}); check("columna nueva migrada, datos intactos", c == 200 and p["marca"] == "Dominicana" and p["nombre"] == "Café molido", str(p))
    c, p, _ = req("POST", "/api/categorias", {"nombre": "Bebidas"}); check("modelo nuevo disponible", c == 201)
    time.sleep(1.1)
    open(dtp, "a").write("\nmodel Roto { x: txt }\n")
    for _ in range(30):
        c, st, _ = req("GET", "/_status")
        if st["error"]: break
        time.sleep(0.2)
    check("error de sintaxis se reporta con línea y no tumba la app", bool(st["error"]) and "¿quisiste decir 'text'?" in st["error"], str(st))
    c, _, _ = req("GET", "/api/productos?limit=1"); check("la versión anterior sigue sirviendo", c == 200)

    # =================== v0.6: tienda (ref, enum, date, datetime, CSV) ===================
    tdir = tempfile.mkdtemp()
    tdtp = os.path.join(tdir, "tienda.dpx")
    shutil.copy(os.path.join(ROOT, "examples", "tienda.dpx"), tdtp)
    s2 = socket.socket(); s2.bind(("127.0.0.1", 0)); PORT2 = s2.getsockname()[1]; s2.close()
    BASE = f"http://127.0.0.1:{PORT2}"; PORT = PORT2
    proc2 = subprocess.Popen([DPX, "run", tdtp, "--port", str(PORT2), "--db", os.path.join(tdir, "t.db")], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    extra.append(proc2)
    for _ in range(50):
        try: urllib.request.urlopen(BASE + "/health", timeout=1); break
        except Exception: time.sleep(0.1)
    print("-- v0.6: relaciones, enum, fechas, CSV")
    c, cl, _ = req("POST", "/api/clientes", {"nombre": "Ana", "email": "ana@x.com", "alta": "2026-03-01"}); check("cliente con date", c == 201 and cl["alta"] == "2026-03-01", str(cl))
    c, e, _ = req("POST", "/api/clientes", {"nombre": "Bad", "alta": "2026-02-30"}); check("date inválida (30 feb) → 422", c == 422 and e["error"]["details"][0]["field"] == "alta")
    c, e, _ = req("POST", "/api/clientes", {"nombre": "Bad", "alta": "01/03/2026"}); check("date en otro formato → 422", c == 422)
    c, pr, _ = req("POST", "/api/productos", {"nombre": "Teclado", "precio": 45}); check("producto", c == 201)
    c, e, _ = req("POST", "/api/pedidos", {"cliente": 999, "producto": 1}); d = e["error"]["details"] if c == 422 else []
    check("ref a registro inexistente → 422 por campo", c == 422 and d[0]["field"] == "cliente" and "no existe Cliente con id 999" in d[0]["message"], str(e))
    c, e, _ = req("POST", "/api/pedidos", {"cliente": "1", "producto": 1}); check("ref con tipo erróneo → 422", c == 422)
    c, e, _ = req("POST", "/api/pedidos", {"cliente": 0, "producto": 1}); check("ref id 0 → 422", c == 422)
    c, e, _ = req("POST", "/api/pedidos", {"producto": 1}); check("ref required faltante → 422", c == 422 and e["error"]["details"][0]["field"] == "cliente")
    c, pe, _ = req("POST", "/api/pedidos", {"cliente": 1, "producto": 1}); check("pedido con defaults (enum y cantidad)", c == 201 and pe["estado"] == "nuevo" and pe["cantidad"] == 1 and pe["entrega"] is None, str(pe))
    c, e, _ = req("PUT", "/api/pedidos/1", {"estado": "volando"}); check("enum inválido → 422 con lista", c == 422 and "nuevo, pagado, enviado, cancelado" in e["error"]["details"][0]["message"])
    c, u, _ = req("PUT", "/api/pedidos/1", {"estado": "pagado", "entrega": "2026-03-05T10:30"}); check("enum y datetime válidos", c == 200 and u["estado"] == "pagado" and u["entrega"] == "2026-03-05T10:30", str(u))
    c, e, _ = req("PUT", "/api/pedidos/1", {"entrega": "2026-03-05 10:30"}); check("datetime sin 'T' → 422", c == 422)
    c, e, _ = req("PUT", "/api/pedidos/1", {"cliente": 77}); check("PUT con ref inexistente → 422", c == 422)
    c, e, _ = req("DELETE", "/api/clientes/1"); check("borrar registro en uso → 409 in_use", c == 409 and e["error"]["code"] == "in_use", str(e))
    c, _, _ = req("GET", "/api/clientes/1"); check("el registro en uso sigue existiendo", c == 200)
    c, pg, _ = req("GET", "/api/pedidos?cliente=1"); check("filtro por ref", c == 200 and pg["total"] == 1)
    c, pg, _ = req("GET", "/api/pedidos?estado=pagado"); check("filtro por enum", c == 200 and pg["total"] == 1)
    for i, d in enumerate(["2025-12-31", "2026-06-15", "2027-01-01"]): req("POST", "/api/clientes", {"nombre": f"Fecha{i}", "alta": d, "email": f"f{i}@x.com"})
    c, pg, _ = req("GET", "/api/clientes?alta_gte=2026-01-01&alta_lte=2026-12-31&order=alta"); check("rango de fechas _gte/_lte", c == 200 and [x["nombre"] for x in pg["data"]] == ["Ana", "Fecha1"], str(pg))
    c, e, _ = req("GET", "/api/clientes?alta_gte=ayer"); check("filtro de fecha inválido → 400", c == 400)
    c, pg, _ = req("GET", "/api/productos?precio_gte=40&precio_lte=50"); check("rango numérico", c == 200 and pg["total"] == 1)
    c, _, _ = req("DELETE", "/api/pedidos/1"); c2, _, _ = req("DELETE", "/api/clientes/1"); check("borrar tras quitar dependencias → 204", c == 204 and c2 == 204)

    # OpenAPI / TS / esquema
    c, spec, _ = req("GET", "/openapi.json"); sch = spec["components"]["schemas"]
    check("OpenAPI: enum, date y ruta de import", sch["Pedido"]["properties"]["estado"]["enum"] == ["nuevo", "pagado", "enviado", "cancelado"] and sch["Cliente"]["properties"]["alta"]["format"] == "date" and "/api/clientes/import" in spec["paths"] and sch["Pedido"]["properties"]["entrega"]["format"] == "date-time")
    c, ts, _ = req("GET", "/client.ts"); check("TS: unión de literales, ref numérico y CSV", '("nuevo" | "pagado" | "enviado" | "cancelado")' in ts and "cliente: number;" in ts and "importCsv" in ts and "csvUrl" in ts)
    c, sc, _ = req("GET", "/_schema"); f = {x["name"]: x for x in sc["models"][2]["fields"]}
    check("_schema: values y refRoute para la UI", f["estado"]["values"][0] == "nuevo" and f["cliente"]["refRoute"] == "clientes" and f["cliente"]["ref"] == "Cliente", str(f["cliente"]))

    # CSV: exportación
    tricky = 'Pérez, "Juan"\nJr'
    req("POST", "/api/clientes", {"nombre": tricky, "email": "pj@x.com"})
    req("POST", "/api/clientes", {"nombre": '=HYPERLINK("http://x")', "email": "inj@x.com"})
    req("POST", "/api/clientes", {"nombre": "+1-809", "email": "inj2@x.com"})
    c, body, h = req("GET", "/api/clientes?format=csv&order=id")
    check("CSV: tipo, BOM y descarga", c == 200 and "text/csv" in h["Content-Type"] and body.startswith("\ufeff") and "clientes.csv" in h["Content-Disposition"])
    rows = list(csv.reader(io.StringIO(body.lstrip("\ufeff"))))
    check("CSV: encabezado correcto", rows[0] == ["id", "nombre", "email", "telefono", "alta"], str(rows[0]))
    names = [r[1] for r in rows[1:]]
    check("CSV: comillas, comas y saltos de línea se conservan", tricky in names)
    check("CSV: neutraliza inyección de fórmulas (= y +)", "'=HYPERLINK(\"http://x\")" in names and "'+1-809" in names and '=HYPERLINK("http://x")' not in names, str(names))
    c, body2, _ = req("GET", "/api/clientes?format=csv&search=Fecha"); check("CSV respeta search", len(list(csv.reader(io.StringIO(body2.lstrip("\ufeff"))))) == 4)
    c, e, _ = req("GET", "/api/clientes?format=xml"); check("format inválido → 400", c == 400)

    # CSV: importación
    def imp(text, route="clientes"): return req("POST", f"/api/{route}/import", raw=text if isinstance(text, bytes) else text.encode(), headers={"Content-Type": "text/csv"})
    def total(route="clientes"): return req("GET", f"/api/{route}?limit=1")[1]["total"]
    n0 = total()
    c, r, _ = imp("\ufeffid,nombre,email,alta\r\n900,Luis,luis@x.com,2026-01-05\r\n901,\"Mar, ía\",maria@x.com,\r\n")
    check("import: BOM, CRLF, comillas e id ignorado", c == 201 and r["inserted"] == 2 and total() == n0 + 2, str(r))
    c, pg, _ = req("GET", "/api/clientes?search=Mar%2C"); check("import: dato con coma guardado", pg["data"][0]["nombre"] == "Mar, ía" and pg["data"][0]["id"] != 901)
    n1 = total()
    c, r, _ = imp("nombre,email,alta\nOk1,ok1@x.com,2026-01-01\nMalo,malo@x.com,2026-02-30\nOk2,ok2@x.com,2026-01-02\nSinNombre,,2026-01-03\n,x@x.com,\n")
    det = r["error"]["details"] if c == 422 else []
    check("import: errores por fila y NADA se inserta", c == 422 and r["error"]["code"] == "import_failed" and total() == n1 and {(d["row"], d["field"]) for d in det} == {(3, "alta"), (6, "nombre")}, str(det))
    c, r, _ = imp("nombre,color\nA,rojo\n"); check("import: columna desconocida → 422", c == 422 and r["error"]["details"][0]["field"] == "color")
    c, r, _ = imp("nombre,nombre\nA,B\n"); check("import: columna repetida → 422", c == 422)
    c, r, _ = imp("nombre,email\nSolo\n"); check("import: nº de columnas distinto → 422", c == 422 and r["error"]["details"][0]["row"] == 2)
    c, r, _ = imp(""); check("import: cuerpo vacío → 400", c == 400)
    c, r, _ = imp('nombre\n"sin cerrar\n'); check("import: comillas sin cerrar → 400", c == 400)
    n2 = total()
    c, r, _ = imp("nombre,email\nNuevo1,nuevo1@x.com\nDup,luis@x.com\n"); check("import: duplicado unique → 409 y rollback total", c == 409 and total() == n2, str(r))
    c, r, _ = imp("nombre,email\n" + "".join(f"B{i},b{i}@x.com\n" for i in range(5001))); check("import: más de 5000 filas → 422", c == 422)
    c, r, _ = imp("cliente,producto,cantidad,estado,entrega\n2,1,3,enviado,2026-04-01T09:00\n2,1,,,\n", "pedidos"); check("import con ref, enum y datetime", c == 201 and r["inserted"] == 2, str(r))
    c, pg, _ = req("GET", "/api/pedidos?limit=10&order=id"); check("import: defaults aplicados en celdas vacías", pg["data"][1]["estado"] == "nuevo" and pg["data"][1]["cantidad"] == 1 and pg["data"][0]["cantidad"] == 3, str(pg["data"]))
    c, r, _ = imp("cliente,producto\n999,1\n", "pedidos"); check("import: ref inexistente → 422 con fila", c == 422 and r["error"]["details"][0]["row"] == 2 and r["error"]["details"][0]["field"] == "cliente", str(r))
    c, r, _ = imp("cliente,producto,cantidad\n2,1,abc\n", "pedidos"); check("import: número inválido → 422", c == 422 and r["error"]["details"][0]["field"] == "cantidad")
    c, r, _ = req("GET", "/api/clientes/import"); check("GET /import → 405", c == 405)

    # CLI: check --json, new, alias .dtp
    def cli(*a, cwd=None): return subprocess.run([DPX, *a], capture_output=True, text=True, cwd=cwd)
    r = cli("check", tdtp, "--json"); j = json.loads(r.stdout)
    check("check --json válido", r.returncode == 0 and j["ok"] is True and j["app"] == "Tienda" and j["models"][2]["fields"][0]["type"] == "ref" and j["diagnostics"] == [], r.stdout[:200])
    bad = os.path.join(tdir, "bad.dpx"); open(bad, "w", encoding="utf-8").write('db "café" model A { x: txt }\n')
    r = cli("check", bad, "--json"); j = json.loads(r.stdout); d = j["diagnostics"][0]
    check("check --json con error: línea, columna (en caracteres) y sugerencia", r.returncode == 1 and j["ok"] is False and d["line"] == 1 and d["col"] == 24 and d["suggestion"] == "text", r.stdout)
    r = cli("check", os.path.join(tdir, "nada.dpx"), "--json"); check("check --json con archivo inexistente", r.returncode == 1 and json.loads(r.stdout)["ok"] is False)
    r = cli("new", "tienda", "mia.dpx", cwd=tdir); check("dpx new crea .dpx desde plantilla", r.returncode == 0 and os.path.exists(os.path.join(tdir, "mia.dpx")))
    r = cli("new", "tienda", "mia.dpx", cwd=tdir); check("dpx new no sobrescribe", r.returncode == 1)
    r = cli("new", "tareas", cwd=tdir); check("dpx new usa .dpx por defecto", r.returncode == 0 and os.path.exists(os.path.join(tdir, "tareas.dpx")))
    r = cli("check", os.path.join(tdir, "mia.dpx")); check("la plantilla generada es válida", r.returncode == 0 and "Pedido" in r.stdout)
    legacy = os.path.join(tdir, "viejo.dtp"); shutil.copy(os.path.join(tdir, "mia.dpx"), legacy)
    r = cli("check", legacy); check("alias .dtp funciona con aviso de desuso", r.returncode == 0 and "en desuso" in r.stderr and "Pedido" in r.stdout, r.stderr)
    r = cli("check", os.path.join(tdir, "mia.dpx")); check("archivo .dpx no emite aviso", "en desuso" not in r.stderr)
    good = os.path.join(tdir, "mia.dpx")
    r1 = subprocess.run([DPX, "check", "--json", good], capture_output=True, text=True)
    r2 = subprocess.run([DPX, "check", good, "--json"], capture_output=True, text=True)
    check("check acepta --json antes o después del archivo", r1.returncode == 0 and r1.stdout == r2.stdout and json.loads(r1.stdout)["ok"] is True, r1.stdout)
    r = subprocess.run([DPX, "ts", "-o", os.path.join(tdir, "c.ts"), good], capture_output=True, text=True)
    check("ts acepta -o antes del archivo", r.returncode == 0 and os.path.exists(os.path.join(tdir, "c.ts")), r.stderr)
    r = subprocess.run([DPX, "check", "-", "--json", "--name", "mem.dpx"], input="model A {\n  x: txt\n}\n", capture_output=True, text=True)
    j = json.loads(r.stdout) if r.stdout else {}
    check("check - --json lee stdin (texto sin guardar) y usa --name", r.returncode == 1 and j["diagnostics"][0]["file"] == "mem.dpx" and j["diagnostics"][0]["line"] == 2 and j["diagnostics"][0]["suggestion"] == "text", r.stdout)
    r = subprocess.run([DPX, "check", "-", "--json"], input="model A { x: text }", capture_output=True, text=True)
    check("check - --json válido devuelve modelos", r.returncode == 0 and json.loads(r.stdout)["ok"] is True)

    # =================== v0.7: reglas check, campos calculados, autenticación ===================
    print("-- v0.7: check, campos calculados, token")
    def start(file, *args, env=None):
        sk = socket.socket(); sk.bind(("127.0.0.1", 0)); pt = sk.getsockname()[1]; sk.close()
        e = dict(os.environ); e.pop("DPX_TOKEN", None); e.update(env or {})
        pr = subprocess.Popen([DPX, "run", file, "--port", str(pt), "--db", os.path.join(os.path.dirname(file), "t.db"), *args],
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=e)
        extra.append(pr)
        b = f"http://127.0.0.1:{pt}"
        for _ in range(50):
            try: urllib.request.urlopen(b + "/health", timeout=1); break
            except Exception: time.sleep(0.1)
        return pr, b, pt
    rdir = tempfile.mkdtemp(); rdpx = os.path.join(rdir, "reservas.dpx")
    shutil.copy(os.path.join(ROOT, "examples", "reservas.dpx"), rdpx)
    proc3, BASE, PORT = start(rdpx)
    ok1 = {"huesped": "Ana", "inicio": "2026-03-01", "fin": "2026-03-05", "noches": 4, "precio_noche": 100, "descuento": 10}
    c, r1, _ = req("POST", "/api/reservas", ok1)
    check("calculados en la respuesta de POST", c == 201 and r1["subtotal"] == 400 and r1["total"] == 360 and r1["etiqueta"] == "ANA (2026-03-01)" and r1["vip"] is False, str(r1))
    check("orden declarado: id, campos y calculados", list(r1.keys()) == ["id", "huesped", "inicio", "fin", "noches", "precio_noche", "descuento", "subtotal", "total", "etiqueta", "vip"], str(list(r1.keys())))
    c, r2, _ = req("POST", "/api/reservas", {"huesped": "Luis", "inicio": "2026-04-01", "fin": "2026-04-11", "noches": 10, "precio_noche": 200})
    check("default de descuento y vip calculado", c == 201 and r2["descuento"] == 0 and r2["total"] == 2000 and r2["vip"] is True, str(r2))
    c, g, _ = req("GET", "/api/reservas/1"); check("GET incluye calculados", c == 200 and g["total"] == 360)
    c, pg, _ = req("GET", "/api/reservas?order=-id"); check("listado incluye calculados", c == 200 and [x["total"] for x in pg["data"]] == [2000, 360], str(pg)[:200])
    def det(c, e): return e["error"]["details"] if c == 422 else []
    c, e, _ = req("POST", "/api/reservas", dict(ok1, total=1)); d = det(c, e)
    check("enviar un campo calculado → 422", c == 422 and d[0]["field"] == "total" and "calculado" in d[0]["message"], str(e))
    c, e, _ = req("POST", "/api/reservas", dict(ok1, fin="2026-03-01")); d = det(c, e)
    check("check de campo: mensaje propio y campo", c == 422 and d[0]["field"] == "fin" and d[0]["message"] == "la salida debe ser posterior a la entrada", str(e))
    c, e, _ = req("POST", "/api/reservas", dict(ok1, descuento=80)); d = det(c, e)
    check("check con 'and' y comparaciones", c == 422 and d[0]["message"] == "el descuento va de 0 a 50", str(e))
    c, e, _ = req("POST", "/api/reservas", dict(ok1, noches=400, fin="2027-04-05")); d = det(c, e)
    check("check de modelo (sin campo)", c == 422 and d[0]["field"] == "" and d[0]["message"] == "máximo 365 noches por reserva", str(e))
    c, e, _ = req("POST", "/api/reservas", dict(ok1, fin="2026-02-01", descuento=99)); d = det(c, e)
    check("todas las reglas incumplidas se informan juntas", c == 422 and len(d) == 2, str(e))
    c, e, _ = req("POST", "/api/reservas", dict(ok1, precio_noche="x", fin="2026-02-01")); d = det(c, e)
    check("si falla la validación de tipos no se evalúan las reglas", c == 422 and all(x["field"] == "precio_noche" for x in d), str(e))
    c, e, _ = req("PUT", "/api/reservas/1", {"inicio": "2026-03-10"}); d = det(c, e)
    check("PUT evalúa las reglas sobre el registro completo", c == 422 and d[0]["field"] == "fin", str(e))
    c, u, _ = req("PUT", "/api/reservas/1", {"noches": 6}); check("PUT recalcula los campos calculados", c == 200 and u["subtotal"] == 600 and u["total"] == 540, str(u))
    c, u, _ = req("PUT", "/api/reservas/1", {"descuento": None}); check("vacío se propaga y la regla no falla", c == 200 and u["descuento"] is None and u["total"] is None and u["vip"] is None, str(u))
    req("PUT", "/api/reservas/1", {"descuento": 10})
    c, pg, _ = req("GET", "/api/reservas?order=total"); check("ordenar ascendente por campo calculado", c == 200 and [x["total"] for x in pg["data"]] == [540, 2000], str(pg))
    c, pg, _ = req("GET", "/api/reservas?order=-total"); check("ordenar descendente por campo calculado", c == 200 and [x["total"] for x in pg["data"]] == [2000, 540], str(pg))
    c, pg, _ = req("GET", "/api/reservas?total=540"); check("filtrar por igualdad en calculado", c == 200 and pg["total"] == 1 and pg["data"][0]["huesped"] == "Ana", str(pg))
    c, pg, _ = req("GET", "/api/reservas?total_gte=1000"); check("filtrar por rango >= en calculado", c == 200 and pg["total"] == 1 and pg["data"][0]["huesped"] == "Luis", str(pg))
    c, pg, _ = req("GET", "/api/reservas?total_lte=600"); check("filtrar por rango <= en calculado", c == 200 and pg["total"] == 1 and pg["data"][0]["huesped"] == "Ana", str(pg))
    c, pg, _ = req("GET", "/api/reservas?vip=true"); check("filtrar por bool calculado", c == 200 and pg["total"] == 1 and pg["data"][0]["huesped"] == "Luis", str(pg))
    c, e, _ = req("GET", "/api/reservas?total_gte=abc"); check("filtro inválido en calculado → 400", c == 400 and "invalid_param" in e["error"]["code"], str(e))
    c, sm, _ = req("GET", "/api/reservas/summary?group=vip&sum=total&avg=subtotal&min=total&max=total&order=-sum_total")
    check("summary agrupando y agregando sobre campos calculados", c == 200 and len(sm["rows"]) == 2 and sm["rows"][0]["vip"] is True and sm["rows"][0]["sum_total"] == 2000 and sm["rows"][1]["sum_total"] == 540 and sm["total"]["count"] == 2 and sm["total"]["sum_total"] == 2540 and sm["total"]["avg_subtotal"] == 1300 and sm["total"]["min_total"] == 540 and sm["total"]["max_total"] == 2000, str(sm))
    c, sm0, _ = req("GET", "/api/reservas/summary?group=vip&sum=total&total_gte=999999")
    check("summary con filtro calculado sin coincidencias devuelve rows vacías y total 0/null", c == 200 and sm0["rows"] == [] and sm0["total"]["count"] == 0 and sm0["total"]["sum_total"] is None, str(sm0))
    c, sm1, _ = req("GET", "/api/reservas/summary?sum=total&total_gte=999999")
    check("summary sin agrupar y sin coincidencias devuelve rows == [total]", c == 200 and sm1["rows"] == [sm1["total"]] and sm1["total"]["count"] == 0 and sm1["total"]["sum_total"] is None, str(sm1))
    c, pg, _ = req("GET", "/api/reservas?search=ana"); check("búsqueda sigue funcionando con calculados", c == 200 and pg["total"] == 1)
    import csv as _csv, io as _io
    txt = urllib.request.urlopen(BASE + "/api/reservas?format=csv&order=-total&total_gte=100").read().decode("utf-8-sig"); rows = list(_csv.reader(_io.StringIO(txt)))
    check("CSV incluye los calculados y respeta filtro/orden calculado", rows[0] == ["id", "huesped", "inicio", "fin", "noches", "precio_noche", "descuento", "subtotal", "total", "etiqueta", "vip"] and [r[8] for r in rows[1:]] == ["2000", "540"], str(rows[:3]))
    c, r, _ = imp("huesped,inicio,fin,noches,precio_noche,subtotal,total\r\nMaría,2026-05-01,2026-05-03,2,50,999,999\r\n", "reservas")
    c2, g2, _ = req("GET", "/api/reservas?order=-id&limit=1")
    check("import ignora columnas calculadas y recalcula", c == 201 and g2["data"][0]["subtotal"] == 100 and g2["data"][0]["total"] == 100, str(r) + str(g2))
    n3 = total("reservas")
    c, r, _ = imp("huesped,inicio,fin,noches,precio_noche\r\nOk,2026-05-01,2026-05-03,2,50\r\nMal,2026-05-05,2026-05-01,2,50\r\n", "reservas")
    d = r["error"]["details"] if c == 422 else []
    check("import: regla check incumplida → fila y campo, nada se inserta", c == 422 and d[0]["row"] == 3 and d[0]["field"] == "fin" and total("reservas") == n3, str(r))
    c, spec, _ = req("GET", "/openapi.json"); sch = spec["components"]["schemas"]
    check("OpenAPI: calculados de solo lectura y fuera de la entrada", sch["Reserva"]["properties"]["total"]["readOnly"] is True and "total" not in sch["ReservaInput"]["properties"], str(sch["ReservaInput"])[:200])
    check("OpenAPI: reglas documentadas en la entrada", "fin > inicio" in sch["ReservaInput"]["description"])
    pnames = {p["name"] for p in spec["paths"]["/api/reservas"]["get"]["parameters"]}
    check("OpenAPI: documenta filtros de campos calculados (total, total_gte, total_lte, vip)", {"total", "total_gte", "total_lte", "vip"} <= pnames, str(sorted(pnames)))
    check("OpenAPI: esquema de seguridad bearer opcional", "bearerAuth" in spec["components"]["securitySchemes"] and {} in spec["security"])
    c, ts, _ = req("GET", "/client.ts"); inp = ts.split("export interface ReservaInput")[1].split("}")[0]
    check("TS: calculado en la interfaz y no en la entrada", "total: number | null;" in ts and "total" not in inp, inp)
    c, sc, _ = req("GET", "/_schema"); f = {x["name"]: x for x in sc["models"][0]["fields"]}
    check("/_schema marca los calculados con su expresión", f["total"]["computed"] is True and f["total"]["expr"].startswith("round("), str(f["total"]))
    c, st, _ = req("GET", "/_status"); check("/_status informa auth=false sin token", st["auth"] is False)
    time.sleep(1.1)
    open(rdpx, "a").write("\nmodel Roto { a: decimal t: decimal = a + zz }\n")
    for _ in range(30):
        c, st, _ = req("GET", "/_status")
        if st["error"]: break
        time.sleep(0.2)
    check("recarga: error de expresión con posición y nombre del modelo", bool(st["error"]) and "no existe en el modelo 'Roto'" in st["error"] and ":" in st["error"], str(st))
    c, _, _ = req("GET", "/api/reservas?limit=1"); check("recarga: la versión anterior sigue sirviendo", c == 200)

    # CLI: errores de expresión
    exprbad = os.path.join(rdir, "mala.dpx"); open(exprbad, "w", encoding="utf-8").write("model P {\n  precio: decimal\n  total: decimal = precioo * 2\n}\n")
    r = subprocess.run([DPX, "check", exprbad, "--json"], capture_output=True, text=True); j = json.loads(r.stdout); d = j["diagnostics"][0]
    check("check --json: error de expresión con línea, columna y sugerencia", r.returncode == 1 and d["line"] == 3 and d["col"] == 20 and d["suggestion"] == "precio", r.stdout)
    r = subprocess.run([DPX, "check", os.path.join(ROOT, "examples", "reservas.dpx")], capture_output=True, text=True)
    check("dpx check muestra reglas y calculados", "check fin > inicio" in r.stdout and "total: decimal = round(" in r.stdout, r.stdout[:300])

    # ---------- autenticación por token ----------
    TOK = subprocess.run([DPX, "token"], capture_output=True, text=True).stdout.strip()
    check("dpx token: 64 caracteres hexadecimales", len(TOK) == 64 and all(ch in "0123456789abcdef" for ch in TOK), TOK)
    check("dpx token es aleatorio", subprocess.run([DPX, "token"], capture_output=True, text=True).stdout.strip() != TOK)
    adir = tempfile.mkdtemp(); adpx = os.path.join(adir, "t.dpx"); shutil.copy(os.path.join(ROOT, "examples", "tareas.dpx"), adpx)
    proc4, BASE, PORT = start(adpx, env={"DPX_TOKEN": TOK})
    auth = {"Authorization": "Bearer " + TOK}
    c, e, h = req("GET", "/api/tareas"); check("sin token → 401 con WWW-Authenticate", c == 401 and e["error"]["code"] == "unauthorized" and h["WWW-Authenticate"] == "Bearer", str(e))
    c, e, _ = req("POST", "/api/tareas", {"titulo": "Sin permiso"}); check("escribir sin token → 401", c == 401)
    bad = TOK[:-1] + ("1" if TOK[-1] == "0" else "0")
    c, e, _ = req("GET", "/api/tareas", headers={"Authorization": "Bearer " + bad}); check("token incorrecto (1 carácter) → 401", c == 401)
    c, e, _ = req("GET", "/api/tareas", headers={"Authorization": TOK}); check("sin el prefijo Bearer → 401", c == 401)
    c, e, _ = req("GET", "/api/tareas", headers={"Authorization": "Bearer " + TOK + "x"}); check("token más largo → 401", c == 401)
    c, e, _ = req("GET", "/api/tareas", headers={"Authorization": "Bearer "}); check("token vacío → 401", c == 401)
    c, t1, _ = req("POST", "/api/tareas", {"titulo": "Con permiso"}, headers=auth); check("token correcto: POST 201", c == 201)
    c, _, _ = req("GET", "/api/tareas", headers=auth); check("token correcto: GET 200", c == 200)
    c, _, _ = req("PUT", f"/api/tareas/{t1['id']}", {"hecha": True}, headers=auth); check("token correcto: PUT 200", c == 200)
    r = urllib.request.Request(BASE + "/api/tareas?format=csv", headers=auth); check("token correcto: exportar CSV", urllib.request.urlopen(r).status == 200)
    c, _, _ = req("DELETE", f"/api/tareas/{t1['id']}", headers=auth); check("token correcto: DELETE 204", c == 204)
    for pth in ["/health", "/", "/docs", "/openapi.json", "/client.ts", "/_schema", "/_status"]:
        c, _, _ = req("GET", pth); check(f"público sin token: {pth}", c == 200)
    c, st, _ = req("GET", "/_status"); check("/_status informa auth=true", st["auth"] is True)
    c, _, h = req("OPTIONS", "/api/tareas"); check("OPTIONS (CORS) no exige token", c == 204)
    r = subprocess.run([DPX, "run", adpx, "--token", "corto"], capture_output=True, text=True, timeout=10)
    check("token demasiado corto se rechaza", r.returncode == 2 and "16 caracteres" in r.stderr, r.stderr)
    TOK2 = subprocess.run([DPX, "token"], capture_output=True, text=True).stdout.strip()
    proc5, BASE, PORT = start(os.path.join(adir, "t.dpx").replace("t.dpx", "t.dpx"), "--token", TOK2)
    c, _, _ = req("GET", "/api/tareas"); c2, _, _ = req("GET", "/api/tareas", headers={"Authorization": "Bearer " + TOK2})
    check("--token también funciona", c == 401 and c2 == 200)

    # ---------- cliente TypeScript con token (ejecución real en Node) ----------
    node = shutil.which("node")
    if node and subprocess.run([node, "-e", "process.exit(+process.versions.node.split('.')[0] >= 22 ? 0 : 1)"]).returncode == 0:
        ts_src = subprocess.run([DPX, "ts", adpx], capture_output=True, text=True).stdout
        open(os.path.join(adir, "client.mts"), "w").write(ts_src)
        proc6, BASE, PORT = start(os.path.join(adir, "t.dpx"), env={"DPX_TOKEN": TOK})
        open(os.path.join(adir, "run.mts"), "w").write("""
import { DetoproxClient, DetoproxError } from "./client.mts";
const base = "%s", token = process.env.TK;
const ok = new DetoproxClient(base, { token });
const t = await ok.tareas.create({ titulo: "Desde TypeScript" });
const l = await ok.tareas.list({ search: "typescript" });
const csv = await ok.tareas.exportCsv();
const imp = await ok.tareas.importCsv("titulo\\nImportada A\\nImportada B\\n");
let sin = "no-error";
try { await new DetoproxClient(base).tareas.list(); } catch (e) { sin = e instanceof DetoproxError ? "401:" + e.status + ":" + e.code : "otro"; }
let mal = "no-error";
try { await new DetoproxClient(base, { token: "x".repeat(40) }).tareas.get(t.id); } catch (e) { mal = String(e.status); }
console.log(JSON.stringify({ id: t.id, found: l.total, csvHasHeader: csv.includes("titulo"), inserted: imp.inserted, sin, mal }));
""" % BASE)
        r = subprocess.run([node, "--experimental-strip-types", "--no-warnings", os.path.join(adir, "run.mts")], capture_output=True, text=True, env=dict(os.environ, TK=TOK), timeout=30)
        try: out = json.loads(r.stdout.strip().splitlines()[-1])
        except Exception: out = {}
        check("cliente TS con token: create/list/exportCsv/importCsv", out.get("found") == 1 and out.get("csvHasHeader") is True and out.get("inserted") == 2, r.stdout + r.stderr[:300])
        check("cliente TS sin token → DetoproxError 401", out.get("sin") == "401:401:unauthorized", str(out))
        check("cliente TS con token erróneo → 401", out.get("mal") == "401", str(out))
    else:
        print("  (node >= 22 no disponible: se omite la prueba del cliente TS)")
    # =================== v0.8: flujos de estado y acciones ===================
    print("-- v0.8: flujos y acciones")
    fdir = tempfile.mkdtemp(); fdpx = os.path.join(fdir, "pedidos.dpx")
    shutil.copy(os.path.join(ROOT, "examples", "pedidos.dpx"), fdpx)
    proc7, BASE, PORT = start(fdpx)
    hoy = time.strftime("%Y-%m-%d", time.gmtime())
    msg = lambda e: e["error"]["details"][0]["message"] if isinstance(e, dict) and e.get("error", {}).get("details") else ""
    c, p1, _ = req("POST", "/api/pedidos", {"cliente": "Ana", "total": 50})
    check("crear: estado inicial por defecto y acción 'on nuevo'", c == 201 and p1["estado"] == "nuevo" and p1["creado"] == hoy and p1["pagado_en"] is None, str(p1))
    c, e, _ = req("POST", "/api/pedidos", {"cliente": "Luis", "total": 9, "estado": "pagado"})
    check("crear con un estado que no es el inicial → 422", c == 422 and e["error"]["details"][0]["field"] == "estado" and "estado inicial" in msg(e), str(e))
    c, e, _ = req("POST", "/api/pedidos", {"cliente": "Eva", "total": 3, "estado": "nuevo"}); check("crear con el estado inicial explícito", c == 201)
    c, e, _ = req("PUT", "/api/pedidos/1", {"estado": "enviado"})
    check("transición no permitida → 422 y lista las opciones", c == 422 and "no se puede pasar de 'nuevo' a 'enviado'" in msg(e) and "pagado, cancelado" in msg(e), str(e))
    c, g, _ = req("GET", "/api/pedidos/1"); check("la transición rechazada no cambió nada", g["estado"] == "nuevo" and g["pagado_en"] is None)
    c, u, _ = req("PUT", "/api/pedidos/1", {"estado": "pagado"})
    check("nuevo → pagado ejecuta 'on pagado set pagado_en = today()'", c == 200 and u["estado"] == "pagado" and u["pagado_en"] == hoy and u["enviado_en"] is None, str(u))
    c, u, _ = req("PUT", "/api/pedidos/1", {"estado": "pagado", "total": 55})
    check("mismo estado + otros cambios: permitido", c == 200 and u["total"] == 55 and u["pagado_en"] == hoy)
    c, u, _ = req("PUT", "/api/pedidos/1", {"total": 60}); check("PUT sin tocar el estado", c == 200 and u["estado"] == "pagado")
    c, u, _ = req("PUT", "/api/pedidos/1", {"estado": "enviado"}); check("pagado → enviado ejecuta su acción", c == 200 and u["enviado_en"] == hoy, str(u))
    c, e, _ = req("PUT", "/api/pedidos/1", {"estado": "cancelado"}); check("enviado → cancelado no permitido", c == 422 and "entregado" in msg(e), str(e))
    c, u, _ = req("PUT", "/api/pedidos/1", {"estado": "entregado"}); check("enviado → entregado", c == 200 and u["estado"] == "entregado")
    c, e, _ = req("PUT", "/api/pedidos/1", {"estado": "nuevo"}); check("un estado final no tiene salida", c == 422 and "estado final" in msg(e), str(e))
    c, e, _ = req("PUT", "/api/pedidos/1", {"estado": None}); check("estado = null → 422", c == 422 and "vacío" in msg(e), str(e))
    c, e, _ = req("PUT", "/api/pedidos/1", {"estado": "inventado"}); check("valor fuera del enum → 422", c == 422)
    c, p2, _ = req("POST", "/api/pedidos", {"cliente": "Mario", "total": 20})
    c, u, _ = req("PUT", f"/api/pedidos/{p2['id']}", {"estado": "pagado", "pagado_en": "2020-01-01"})
    check("la acción prevalece sobre un valor enviado a mano", c == 200 and u["pagado_en"] == hoy, str(u))
    c, p3, _ = req("POST", "/api/pedidos", {"cliente": "Rosa", "total": 5})
    c, e, _ = req("PUT", f"/api/pedidos/{p3['id']}", {"enviado_en": "2026-01-01"})
    check("las reglas check se aplican después de los flujos", c == 422 and "sin pago" in msg(e), str(e))
    c, u, _ = req("PUT", f"/api/pedidos/{p3['id']}", {"estado": "cancelado"}); check("nuevo → cancelado", c == 200)
    c, e, _ = req("PUT", f"/api/pedidos/{p3['id']}", {"estado": "pagado"}); check("cancelado es final", c == 422)
    csv_ok = "cliente,total\r\nCarla,10\r\nDavid,20\r\n"
    c, r, _ = req("POST", "/api/pedidos/import", raw=csv_ok.encode(), headers={"Content-Type": "text/csv"})
    check("importar CSV: filas entran en el estado inicial y con sus acciones", c == 201 and r["inserted"] == 2, str(r))
    antes = req("GET", "/api/pedidos?limit=1")[1]["total"]
    csv_bad = "cliente,total,estado\r\nEli,10,nuevo\r\nFer,20,pagado\r\n"
    c, e, _ = req("POST", "/api/pedidos/import", raw=csv_bad.encode(), headers={"Content-Type": "text/csv"})
    check("importar CSV con un estado no inicial: error en esa fila y no entra nada", c == 422 and e["error"]["details"][0]["row"] == 3 and req("GET", "/api/pedidos?limit=1")[1]["total"] == antes, str(e))
    c, sch, _ = req("GET", "/_schema"); fl = sch["models"][0]["flows"][0]
    check("/_schema describe el flujo (inicial, destinos, finales, acciones)", fl["field"] == "estado" and fl["initial"] == "nuevo" and fl["next"]["nuevo"] == ["pagado", "cancelado"] and set(fl["final"]) == {"entregado", "cancelado"} and len(fl["actions"]) == 3, str(fl))
    c, spec, _ = req("GET", "/openapi.json"); d = spec["components"]["schemas"]["Pedido"]["properties"]["estado"]["description"]
    check("OpenAPI documenta el flujo", "Estado inicial: nuevo" in d and "pagado → enviado, cancelado" in d, d)
    c, ts, _ = req("GET", "/client.ts"); check("client.ts exporta PedidoFlows y documenta el campo", "export const PedidoFlows" in ts and '"nuevo": ["pagado", "cancelado"]' in ts and "Estado inicial: nuevo" in ts)
    time.sleep(1.1)
    src = open(fdpx, encoding="utf-8").read().replace("pagado  -> enviado, cancelado", "pagado  -> enviado, entregado, cancelado")
    open(fdpx, "w", encoding="utf-8").write(src)
    v0 = req("GET", "/_status")[1]["version"]
    for _ in range(30):
        st = req("GET", "/_status")[1]
        if st["version"] > v0: break
        time.sleep(0.2)
    c, p4, _ = req("POST", "/api/pedidos", {"cliente": "Zoe", "total": 1}); req("PUT", f"/api/pedidos/{p4['id']}", {"estado": "pagado"})
    c, u, _ = req("PUT", f"/api/pedidos/{p4['id']}", {"estado": "entregado"})
    check("recarga en vivo: un flujo modificado se aplica sin reiniciar", st["version"] > v0 and c == 200 and u["estado"] == "entregado", str(st) + str(u))
    time.sleep(1.1)
    open(fdpx, "a", encoding="utf-8").write("\nmodel Roto {\n  e: enum(\"a\", \"b\") default \"a\"\n  flow e {\n    a -> c\n  }\n}\n")
    for _ in range(30):
        st = req("GET", "/_status")[1]
        if st["error"]: break
        time.sleep(0.2)
    check("recarga con un flujo inválido: error con posición y la app sigue sirviendo", bool(st["error"]) and "no es un valor de 'e'" in st["error"] and req("GET", "/api/pedidos?limit=1")[0] == 200, str(st))
    r = subprocess.run([DPX, "check", "-", "--json", "--name", "f.dpx"], input='model P {\n e: enum("alta","baja") default "alta"\n flow e {\n  alta -> baj\n }\n}\n', capture_output=True, text=True)
    dg = json.loads(r.stdout)["diagnostics"][0]
    check("check --json: estado inexistente con línea, columna y sugerencia", r.returncode == 1 and (dg["line"], dg["col"], dg.get("suggestion")) == (4, 11, "baja"), r.stdout)
    # =================== v0.9: usuarios, roles, permisos y reglas entre registros ===================
    print("-- v0.9: usuarios, roles y reglas entre registros")
    hdir = tempfile.mkdtemp(); hdpx = os.path.join(hdir, "hotel.dpx"); hdb = os.path.join(hdir, "t.db")
    shutil.copy(os.path.join(ROOT, "examples", "hotel.dpx"), hdpx)
    def cli(*a, input=None): return subprocess.run([DPX, *a], capture_output=True, text=True, input=input)
    def tok(out):
        m = re.search(r"^  ([0-9a-f]{64})$", out, re.M); return m.group(1) if m else None
    def A(t): return {"Authorization": "Bearer " + t}
    proc8, BASE, PORT = start(hdpx); BASE8 = BASE
    c, _, _ = req("GET", "/health"); check("arranque sin usuarios: /health responde", c == 200)
    c, e, h = req("GET", "/api/habitaciones")
    check("archivo con permisos y sin usuarios ni token: la API queda cerrada (401)", c == 401 and h.get("WWW-Authenticate") == "Bearer", str(e))
    c, e, _ = req("GET", "/_me"); check("/_me también exige sesión", c == 401)
    c, st, _ = req("GET", "/_status"); check("/_status indica que hay autenticación", st.get("auth") is True)
    r = cli("users", "add", "ana", hdpx, "--role", "recepcion", "--db", hdb); TA = tok(r.stdout)
    check("dpx users add crea el usuario y muestra el token una sola vez", r.returncode == 0 and TA and "UNA sola vez" in r.stdout, r.stdout + r.stderr)
    TG = tok(cli("users", "add", "gus", hdpx, "--role", "gerente", "--db", hdb).stdout)
    TL = tok(cli("users", "add", "lola", hdpx, "--role", "limpieza", "--db", hdb).stdout)
    r = cli("users", "add", "ana", hdpx, "--role", "recepcion", "--db", hdb); check("usuario duplicado → error", r.returncode == 1 and "ya existe" in r.stderr, r.stderr)
    r = cli("users", "add", "x", hdpx, "--role", "vendedor", "--db", hdb); check("rol no declarado → error que lista los roles válidos", r.returncode == 2 and "recepcion limpieza gerente admin" in r.stderr, r.stderr)
    r = cli("users", "add", "y", hdpx, "--db", hdb); check("falta --role → error", r.returncode == 2 and "falta --role" in r.stderr)
    r = cli("users", "add", "mal nombre", hdpx, "--role", "gerente", "--db", hdb); check("nombre de usuario inválido → error", r.returncode == 2)
    r = cli("users", "list", hdpx, "--db", hdb); check("users list muestra usuarios y roles, nunca tokens", r.returncode == 0 and "ana" in r.stdout and "gerente" in r.stdout and not any(t in r.stdout for t in (TA, TG, TL)))
    con = sqlite3.connect(hdb); rows = con.execute("select name, token_hash from _dpx_users").fetchall(); con.close()
    check("en la base solo está el hash SHA-256 del token, nunca el token", dict(rows)["ana"] == hashlib.sha256(TA.encode()).hexdigest() and not any(t in str(rows) for t in (TA, TG, TL)))
    c, e, _ = req("GET", "/api/habitaciones", headers=A("0" * 64)); check("token desconocido → 401", c == 401)
    c, e, _ = req("GET", "/api/habitaciones", headers={"Authorization": "Basic abc"}); check("esquema distinto de Bearer → 401", c == 401)
    c, e, _ = req("POST", "/api/habitaciones", {"numero": "101", "tarifa": 80}, headers=A(TA))
    check("recepción no puede crear habitaciones → 403 y dice quién sí", c == 403 and e["error"]["code"] == "forbidden" and "'recepcion'" in e["error"]["message"] and "gerente" in e["error"]["message"], str(e))
    c, h1, _ = req("POST", "/api/habitaciones", {"numero": "101", "piso": 1, "tarifa": 80}, headers=A(TG)); check("el gerente crea habitaciones", c == 201)
    c, h2, _ = req("POST", "/api/habitaciones", {"numero": "102", "piso": 1, "tarifa": 90}, headers=A(TG))
    c, e, _ = req("GET", "/api/habitaciones", headers=A(TL)); check("limpieza puede leer habitaciones (read any)", c == 200 and e["total"] == 2)
    c, e, _ = req("PUT", f"/api/habitaciones/{h1['id']}", {"tarifa": 1}, headers=A(TL)); check("limpieza no puede actualizar habitaciones → 403", c == 403)
    c, e, _ = req("GET", "/api/nada", headers=A(TA)); check("recurso inexistente con sesión → 404", c == 404)
    R = lambda **k: {"habitacion": h1["id"], "huesped": "Ana", "entrada": "2026-12-20", "salida": "2026-12-25", **k}
    c, r1, _ = req("POST", "/api/reservas", R(), headers=A(TA)); check("recepción crea una reserva", c == 201)
    c, e, _ = req("POST", "/api/reservas", R(huesped="Luis", entrada="2026-12-24", salida="2026-12-28"), headers=A(TA))
    check("reserva solapada → 422 con el mensaje propio, atribuido al campo de inicio", c == 422 and e["error"]["details"] == [{"field": "entrada", "message": "la habitación ya está reservada en esas fechas"}], str(e))
    c, e, _ = req("POST", "/api/reservas", R(huesped="Luis", entrada="2026-12-18", salida="2026-12-21"), headers=A(TA)); check("solape por el principio también se detecta", c == 422)
    c, e, _ = req("POST", "/api/reservas", R(huesped="Luis", entrada="2026-12-21", salida="2026-12-23"), headers=A(TA)); check("reserva contenida dentro de otra se detecta", c == 422)
    c, r2, _ = req("POST", "/api/reservas", R(huesped="Eva", entrada="2026-12-25", salida="2026-12-28"), headers=A(TA)); check("salida y entrada el mismo día se permiten (rango semiabierto)", c == 201, str(r2))
    c, r3, _ = req("POST", "/api/reservas", R(huesped="Pía", habitacion=h2["id"]), headers=A(TA)); check("otra habitación, mismas fechas: sin conflicto (per habitacion)", c == 201)
    c, e, _ = req("POST", "/api/reservas", R(huesped="Mal", entrada="2026-12-30", salida="2026-12-29"), headers=A(TA)); check("salida anterior a la entrada: lo rechaza el check, no el solape", c == 422 and "posterior" in e["error"]["details"][0]["message"], str(e))
    c, e, _ = req("PUT", f"/api/reservas/{r2['id']}", {"entrada": "2026-12-22"}, headers=A(TA)); check("actualizar una reserva hacia un solape → 422", c == 422 and e["error"]["details"][0]["field"] == "entrada", str(e))
    c, u, _ = req("PUT", f"/api/reservas/{r1['id']}", {"huesped": "Ana M."}, headers=A(TA)); check("actualizar sin cambiar fechas: el registro no choca consigo mismo", c == 200 and u["huesped"] == "Ana M.", str(u))
    c, e, _ = req("PUT", f"/api/reservas/{r1['id']}", {"salida": "2026-12-26"}, headers=A(TA)); check("ampliar una reserva hasta pisar a la siguiente → 422", c == 422)
    c, u, _ = req("PUT", f"/api/reservas/{r1['id']}", {"estado": "en casa"}, headers=A(TA)); check("recepción: reservada → en casa", c == 200)
    c, e, _ = req("PUT", f"/api/reservas/{r2['id']}", {"estado": "cancelada"}, headers=A(TA))
    check("recepción no puede cancelar (enter cancelada: gerente) → 403", c == 403 and "no puede pasar a 'cancelada'" in e["error"]["message"] and "gerente" in e["error"]["message"], str(e))
    c, g, _ = req("GET", f"/api/reservas/{r2['id']}", headers=A(TA)); check("la cancelación denegada no cambió nada", g["estado"] == "reservada")
    c, u, _ = req("PUT", f"/api/reservas/{r2['id']}", {"estado": "cancelada"}, headers=A(TG)); check("el gerente sí cancela", c == 200 and u["estado"] == "cancelada")
    c, n1, _ = req("POST", "/api/reservas", R(huesped="Nuevo", entrada="2026-12-26", salida="2026-12-28"), headers=A(TA)); check("una reserva cancelada libera la habitación (ignoring estado cancelada)", c == 201, str(n1))
    c, u, _ = req("PUT", f"/api/reservas/{r2['id']}", {"huesped": "Eva C."}, headers=A(TG)); check("y una cancelada puede coexistir con otra en las mismas fechas", c == 200)
    c, e, _ = req("DELETE", f"/api/reservas/{r3['id']}", headers=A(TA)); check("recepción no puede borrar → 403", c == 403 and "delete" in e["error"]["message"])
    c, _, _ = req("DELETE", f"/api/reservas/{r3['id']}", headers=A(TG)); check("el gerente borra → 204", c == 204)
    c, l1, _ = req("POST", "/api/limpiezas", {"habitacion": h1["id"], "fecha": "2026-12-21", "tarea": "sábanas"}, headers=A(TL)); check("limpieza crea una tarea", c == 201)
    c, e, _ = req("POST", "/api/limpiezas", {"habitacion": h1["id"], "fecha": "2026-12-21", "tarea": "sábanas"}, headers=A(TL))
    check("unique(habitacion, fecha, tarea): repetida → 409 que nombra los campos", c == 409 and "combinación" in e["error"]["message"] and "habitacion, fecha, tarea" in e["error"]["message"], str(e))
    c, _, _ = req("POST", "/api/limpiezas", {"habitacion": h1["id"], "fecha": "2026-12-21", "tarea": "toallas"}, headers=A(TL)); check("otra tarea el mismo día: permitida", c == 201)
    c, _, _ = req("POST", "/api/limpiezas", {"habitacion": h1["id"], "fecha": "2026-12-22", "tarea": "sábanas"}, headers=A(TL)); check("la misma tarea otro día: permitida", c == 201)
    c, e, _ = req("POST", "/api/limpiezas", {"habitacion": h1["id"], "fecha": "2026-12-23", "tarea": "x"}, headers=A(TA)); check("recepción no puede crear tareas de limpieza → 403", c == 403)
    c, me, _ = req("GET", "/_me", headers=A(TL))
    check("/_me describe el rol y sus permisos", me["name"] == "lola" and me["role"] == "limpieza" and me["super"] is False and me["can"]["limpiezas"]["create"] is True and me["can"]["habitaciones"]["create"] is False and me["can"]["reservas"]["update"] is False, str(me))
    c, me, _ = req("GET", "/_me", headers=A(TA)); check("/_me lista los estados que el rol no puede alcanzar", me["can"]["reservas"]["denyEnter"] == ["cancelada"] and me["can"]["reservas"]["update"] is True)
    csv_ok = "habitacion,huesped,entrada,salida\r\n%d,Nora,2027-01-10,2027-01-12\r\n%d,Omar,2027-01-12,2027-01-15\r\n" % (h2["id"], h2["id"])
    c, r, _ = req("POST", "/api/reservas/import", raw=csv_ok.encode(), headers={**A(TA), "Content-Type": "text/csv"}); check("importar CSV con permiso de crear", c == 201 and r["inserted"] == 2, str(r))
    antes = req("GET", "/api/reservas?limit=1", headers=A(TA))[1]["total"]
    csv_bad = "habitacion,huesped,entrada,salida\r\n%d,P1,2027-02-01,2027-02-05\r\n%d,P2,2027-02-04,2027-02-08\r\n" % (h2["id"], h2["id"])
    c, e, _ = req("POST", "/api/reservas/import", raw=csv_bad.encode(), headers={**A(TA), "Content-Type": "text/csv"})
    check("importar CSV con filas que se pisan entre sí: error en la fila 3 y no entra nada", c == 422 and e["error"]["details"][0]["row"] == 3 and e["error"]["details"][0]["field"] == "entrada" and req("GET", "/api/reservas?limit=1", headers=A(TA))[1]["total"] == antes, str(e))
    c, e, _ = req("POST", "/api/reservas/import", raw=csv_ok.encode(), headers={**A(TL), "Content-Type": "text/csv"}); check("importar sin permiso de crear → 403", c == 403)
    c, t, h = req("GET", "/api/reservas?format=csv", headers=A(TL)); check("exportar CSV con permiso de lectura", c == 200 and "text/csv" in h["Content-Type"])
    mk = lambda i: req("POST", "/api/reservas", {"habitacion": h2["id"], "huesped": f"C{i}", "entrada": "2027-06-01", "salida": "2027-06-10"}, headers=A(TA))[0]
    with cf.ThreadPoolExecutor(16) as ex: codes = list(ex.map(mk, range(24)))
    check("24 reservas simultáneas de la misma habitación: entra exactamente una (comprobación atómica)", codes.count(201) == 1 and codes.count(422) == 23, str(sorted(codes)))
    c, spec, _ = req("GET", "/openapi.json")
    check("OpenAPI marca los roles de cada operación (x-roles)", spec["paths"]["/api/reservas/{id}"]["put"]["x-roles"] == ["recepcion", "gerente", "admin"] and spec["paths"]["/api/habitaciones"]["get"]["x-roles"] == ["any"], str(spec["paths"]["/api/reservas/{id}"]["put"]))
    c, sch, _ = req("GET", "/_schema"); mres = [m for m in sch["models"] if m["name"] == "Reserva"][0]
    check("/_schema expone roles y permisos", sch["roles"] == ["recepcion", "limpieza", "gerente"] and mres["access"]["enter"] == {"cancelada": ["gerente"]} and mres["access"]["actions"]["read"] == ["any"], str(mres["access"]))
    c, ts, _ = req("GET", "/client.ts"); check("client.ts trae me() y la interfaz Me", "me(): Promise<Me>" in ts and "export interface Me" in ts)
    TOKM = "token-maestro-" + "x" * 24
    proc9, BASE9, PORT9 = start(hdpx, env={"DPX_TOKEN": TOKM})
    BASE = BASE9
    c, me, _ = req("GET", "/_me", headers=A(TOKM)); check("DPX_TOKEN sigue funcionando como superusuario (admin)", c == 200 and me["super"] is True and me["role"] == "admin" and me["can"]["reservas"]["delete"] is True, str(me))
    c, _, _ = req("DELETE", f"/api/reservas/{n1['id']}", headers=A(TOKM)); check("el token maestro puede todo (borrar sin ser gerente)", c == 204)
    c, e, _ = req("GET", "/api/reservas", headers=A(TA)); check("en ese mismo servidor los usuarios con rol también entran", c == 200)
    BASE = BASE8
    r = cli("users", "remove", "lola", hdpx, "--db", hdb); check("users remove elimina al usuario", r.returncode == 0)
    c, _, _ = req("GET", "/api/habitaciones", headers=A(TL)); check("su token deja de funcionar al instante (sin reiniciar)", c == 401)
    r = cli("users", "remove", "lola", hdpx, "--db", hdb); check("borrar un usuario inexistente → error", r.returncode == 1)
    r = cli("users", "token", "gus", hdpx, "--db", hdb); TG2 = tok(r.stdout)
    c1, _, _ = req("GET", "/api/habitaciones", headers=A(TG)); c2, _, _ = req("GET", "/api/habitaciones", headers=A(TG2))
    check("users token renueva: el anterior muere y el nuevo funciona", r.returncode == 0 and TG2 and TG2 != TG and c1 == 401 and c2 == 200)
    r = cli("users", "token", "nadie", hdpx, "--db", hdb); check("renovar el token de un usuario inexistente → error", r.returncode == 1)
    time.sleep(1.1)
    src = open(hdpx, encoding="utf-8").read().replace("    delete gerente\n    enter  cancelada gerente", "    delete gerente, recepcion\n    enter  cancelada gerente")
    assert "delete gerente, recepcion" in src
    open(hdpx, "w", encoding="utf-8").write(src)
    v0 = req("GET", "/_status")[1]["version"]
    for _ in range(30):
        stt = req("GET", "/_status")[1]
        if stt["version"] > v0: break
        time.sleep(0.2)
    c, _, _ = req("DELETE", f"/api/reservas/{r1['id']}", headers=A(TA))
    check("recarga en vivo: un cambio de permisos se aplica sin reiniciar", stt["version"] > v0 and c == 204, str(stt))
    # modelo sin access cuando hay roles declarados: solo admin (cerrado por defecto)
    d2 = tempfile.mkdtemp(); f2 = os.path.join(d2, "s.dpx"); open(f2, "w", encoding="utf-8").write("roles a\nmodel P { x: text }\n")
    proc10, BASE, PORT = start(f2)
    U1 = tok(cli("users", "add", "u1", f2, "--role", "a", "--db", os.path.join(d2, "t.db")).stdout); U2 = tok(cli("users", "add", "u2", f2, "--role", "admin", "--db", os.path.join(d2, "t.db")).stdout)
    c, e, _ = req("GET", "/api/pes", headers=A(U1)); check("con roles declarados, un modelo sin 'access' es solo para admin (403)", c == 403 and "solo admin" in e["error"]["message"], str(e))
    c, _, _ = req("GET", "/api/pes", headers=A(U2)); check("…y el admin sí puede", c == 200)
    # sin roles ni access: crear un usuario empieza a exigir token, y todo usuario con sesión puede todo
    d3 = tempfile.mkdtemp(); f3 = os.path.join(d3, "t.dpx"); shutil.copy(os.path.join(ROOT, "examples", "tareas.dpx"), f3)
    proc11, BASE, PORT = start(f3)
    c, _, _ = req("GET", "/api/tareas"); check("app sin permisos ni usuarios: abierta como siempre", c == 200)
    U3 = tok(cli("users", "add", "bob", f3, "--role", "admin", "--db", os.path.join(d3, "t.db")).stdout)
    c, _, _ = req("GET", "/api/tareas"); c2, _, _ = req("GET", "/api/tareas", headers=A(U3))
    check("al crear el primer usuario la API pasa a exigir token (sin reiniciar)", c == 401 and c2 == 200)
    r = cli("users", "add", "bob2", f3, "--role", "gerente", "--db", os.path.join(d3, "t.db")); check("sin 'roles' declarados solo existe el rol admin", r.returncode == 2 and "admin" in r.stderr, r.stderr)
    r = subprocess.run([DPX, "check", "-", "--json", "--name", "a.dpx"], input="roles recepcion\nmodel P {\n x: text\n access {\n  read recepcon\n }\n}\n", capture_output=True, text=True)
    dg = json.loads(r.stdout)["diagnostics"][0]
    check("check --json: rol mal escrito con línea, columna y sugerencia", r.returncode == 1 and (dg["line"], dg["col"], dg.get("suggestion")) == (5, 8, "recepcion"), r.stdout)
    r = subprocess.run([DPX, "run", hdpx, "--port", "0"], capture_output=True, text=True, timeout=3) if False else None
    # =================== v0.10: inicio de sesión, resúmenes, copias de seguridad y guía para IA ===================
    print("-- v0.10: login con contraseña, sesiones, resúmenes, copias, dpx prompt")
    ldir = tempfile.mkdtemp(); ldpx = os.path.join(ldir, "hotel.dpx"); ldb = os.path.join(ldir, "t.db")
    shutil.copy(os.path.join(ROOT, "examples", "hotel.dpx"), ldpx)
    PW = "clave-segura-123"
    def passwd(name, pw, f=ldpx, db=ldb): return cli("users", "passwd", name, f, "--db", db, input=pw + "\n")
    TA = tok(cli("users", "add", "ana", ldpx, "--role", "recepcion", "--db", ldb).stdout); TG = tok(cli("users", "add", "gus", ldpx, "--role", "gerente", "--db", ldb).stdout)
    tok(cli("users", "add", "lola", ldpx, "--role", "limpieza", "--db", ldb).stdout)
    r = passwd("ana", "corta"); check("contraseña corta → error", r.returncode == 2 and "al menos 10" in r.stderr, r.stderr)
    r = passwd("ana", "ana"); check("contraseña igual al nombre → error", r.returncode == 2)
    r = passwd("nadie", PW); check("contraseña de un usuario inexistente → error que dice cómo crearlo", r.returncode == 1 and "dpx users add nadie" in r.stderr, r.stderr)
    r = passwd("ana", PW); check("dpx users passwd guarda la contraseña (entrada sin terminal)", r.returncode == 0 and "guardada" in r.stdout, r.stdout + r.stderr)
    check("gus con contraseña también", passwd("gus", PW).returncode == 0)
    r = cli("users", "list", ldpx, "--db", ldb); check("users list indica quién tiene contraseña", re.search(r"ana\s+recepcion\s+sí", r.stdout) and re.search(r"lola\s+limpieza\s+no", r.stdout), r.stdout)
    con = sqlite3.connect(ldb); row = con.execute("select pass_salt, pass_hash, pass_iter from _dpx_users where name='ana'").fetchone()
    alltxt = " ".join(str(v) for t in ("_dpx_users",) for rw in con.execute("select * from " + t) for v in rw); con.close()
    check("en la base: sal de 32 hex, hash PBKDF2 de 64 hex, 120000 iteraciones, y la contraseña no aparece", re.fullmatch(r"[0-9a-f]{32}", row[0]) and re.fullmatch(r"[0-9a-f]{64}", row[1]) and row[2] == 120000 and PW not in alltxt, str(row))
    check("PBKDF2 en C++ coincide con la implementación de referencia de Python", row[1] == hashlib.pbkdf2_hmac("sha256", PW.encode(), row[0].encode(), 120000, 32).hex())
    proc12, BASE, PORT = start(ldpx, "--session-hours", "1")
    LBASE = BASE
    c, j, h = req("POST", "/_login", {"user": "ana", "password": PW})
    check("login correcto → 200 con token, caducidad, nombre y rol; sin caché", c == 200 and re.fullmatch(r"[0-9a-f]{64}", j["token"]) and j["name"] == "ana" and j["role"] == "recepcion" and 3500 < j["expires"] - time.time() <= 3601 and h.get("Cache-Control") == "no-store", str(j))
    ST = j["token"]
    c, e, _ = req("GET", "/api/habitaciones", headers=A(ST)); check("la sesión sirve como token de la API", c == 200)
    c, me, _ = req("GET", "/_me", headers=A(ST)); check("/_me reconoce la sesión", me["name"] == "ana" and me["session"] is True and me["can"]["habitaciones"]["create"] is False)
    c, e, _ = req("GET", "/api/habitaciones", headers=A(TA)); c2, me2, _ = req("GET", "/_me", headers=A(TA))
    check("los tokens de API de la 0.9 siguen funcionando (no son sesión)", c == 200 and me2["session"] is False)
    con = sqlite3.connect(ldb); srows = con.execute("select token_hash, user, expires from _dpx_sessions").fetchall(); con.close()
    check("la base solo guarda el hash del token de sesión y su caducidad", srows[0][0] == hashlib.sha256(ST.encode()).hexdigest() and srows[0][1] == "ana" and all(ST not in str(r) for r in srows), str(srows))
    c, e1, _ = req("POST", "/_login", {"user": "ana", "password": "x" * 12})
    c2, e2, _ = req("POST", "/_login", {"user": "fantasma", "password": "x" * 12})
    c3, e3, _ = req("POST", "/_login", {"user": "lola", "password": PW})
    check("contraseña mala, usuario inexistente y usuario sin contraseña dan el mismo 401 (no se puede averiguar quién existe)", c == c2 == c3 == 401 and e1 == e2 == e3 and "incorrectos" in e1["error"]["message"], str((e1, e2, e3)))
    c, e, _ = req("POST", "/_login", {"user": "ana"}); check("login sin contraseña → 400", c == 400)
    c, e, _ = req("POST", "/_login", raw=b"no es json", headers={"Content-Type": "application/json"}); check("login con JSON roto → 400", c == 400)
    c, e, _ = req("GET", "/_login"); check("GET /_login → 405", c == 405)
    c, e, _ = req("POST", "/_login", {"user": "x" * 65, "password": "y"}); check("usuario demasiado largo → 400", c == 400)
    t0 = time.time(); req("POST", "/_login", {"user": "fantasma", "password": "z" * 12}); t_unk = time.time() - t0
    t0 = time.time(); req("POST", "/_login", {"user": "ana", "password": "z" * 12}); t_bad = time.time() - t0
    check("un usuario inexistente tarda lo mismo que uno real (se calcula PBKDF2 igualmente)", t_unk > 0.04 and abs(t_unk - t_bad) < 0.15, "%.3f vs %.3f" % (t_unk, t_bad))
    for _ in range(3): req("POST", "/_login", {"user": "ana", "password": "mala-" + "y" * 10})
    c, e, h = req("POST", "/_login", {"user": "ana", "password": "otra-" + "y" * 10})
    c_ok, _, _ = req("POST", "/_login", {"user": "ana", "password": PW})
    check("tras 5 fallos: 429 con Retry-After, y ni la contraseña correcta entra mientras dura", c == 429 and e["error"]["code"] == "too_many_attempts" and 1 <= int(h["Retry-After"]) <= 15 and c_ok == 429 and "Espera" in e["error"]["message"], str((c, e, h.get("Retry-After"), c_ok)))
    c, j2, _ = req("POST", "/_login", {"user": "gus", "password": PW}); check("el bloqueo es por usuario: otro usuario entra sin problema", c == 200)
    c, _, _ = req("GET", "/api/habitaciones", headers=A(ST)); check("el bloqueo de login no afecta a las sesiones ya abiertas", c == 200)
    time.sleep(16)
    c, j3, _ = req("POST", "/_login", {"user": "ana", "password": PW}); check("pasado el bloqueo, la contraseña correcta entra y se reinician los contadores", c == 200)
    c, _, _ = req("POST", "/_logout", headers=A(j3["token"])); c2, _, _ = req("GET", "/api/habitaciones", headers=A(j3["token"]))
    check("logout → 204 y la sesión deja de valer", c == 204 and c2 == 401)
    c, _, _ = req("POST", "/_logout", headers=A("0" * 64)); c2, _, _ = req("POST", "/_logout"); check("logout con token falso o sin token → 204 (no revela nada)", c == 204 and c2 == 204)
    c, _, _ = req("GET", "/api/habitaciones", headers=A(ST)); check("cerrar otra sesión no cierra la primera", c == 200)
    r = passwd("ana", "una-clave-nueva-456"); c, _, _ = req("GET", "/api/habitaciones", headers=A(ST))
    c2, _, _ = req("POST", "/_login", {"user": "ana", "password": PW}); c3, jn, _ = req("POST", "/_login", {"user": "ana", "password": "una-clave-nueva-456"})
    check("cambiar la contraseña cierra las sesiones abiertas y la vieja deja de valer", r.returncode == 0 and c == 401 and c2 == 401 and c3 == 200, str((c, c2, c3)))
    r = cli("users", "remove", "gus", ldpx, "--db", ldb); c, _, _ = req("GET", "/api/habitaciones", headers=A(j2["token"])); c2, _, _ = req("POST", "/_login", {"user": "gus", "password": PW})
    check("borrar un usuario cierra sus sesiones y le impide entrar", r.returncode == 0 and c == 401 and c2 == 401)
    c, e, _ = req("GET", "/"); check("el panel trae el formulario de usuario y contraseña", c == 200 and "/_login" in e and "Contraseña" in e)
    # --- sesión que caduca (servidor aparte)
    proc13, BASE, PORT = start(ldpx, "--session-hours", "0.0006")
    c, jx, _ = req("POST", "/_login", {"user": "ana", "password": "una-clave-nueva-456"}); c1, _, _ = req("GET", "/api/habitaciones", headers=A(jx["token"]))
    time.sleep(3.2); c2, _, _ = req("GET", "/api/habitaciones", headers=A(jx["token"]))
    check("una sesión caduca a la hora configurada (--session-hours)", c == 200 and c1 == 200 and c2 == 401 and jx["expires"] - time.time() < 3, str((c, c1, c2)))
    c, _, _ = req("GET", "/api/habitaciones", headers=A(TA)); check("y el token de API no caduca", c == 200)
    # --- límite por IP (servidor aparte: contadores nuevos)
    proc14, BASE, PORT = start(ldpx)
    codes = [req("POST", "/_login", {"user": f"usuario{i}", "password": "x" * 12})[0] for i in range(10)]
    c, e, h = req("POST", "/_login", {"user": "ana", "password": "una-clave-nueva-456"})
    check("10 fallos desde una misma IP (con usuarios distintos) bloquean esa IP", codes == [401] * 10 and c == 429 and "Retry-After" in h, str((codes, c)))
    # --- migración desde una base de la 0.9 (sin columnas de contraseña)
    mdir = tempfile.mkdtemp(); mdpx = os.path.join(mdir, "m.dpx"); mdb = os.path.join(mdir, "t.db")
    shutil.copy(os.path.join(ROOT, "examples", "hotel.dpx"), mdpx)
    con = sqlite3.connect(mdb); con.execute("create table _dpx_users (name text primary key, role text not null, token_hash text not null unique, created text not null)")
    OLD = "ab" * 32; con.execute("insert into _dpx_users values ('vieja','gerente',?, '2026-01-01')", (hashlib.sha256(OLD.encode()).hexdigest(),)); con.commit(); con.close()
    r = cli("users", "list", mdpx, "--db", mdb); cols = [x[1] for x in sqlite3.connect(mdb).execute("pragma table_info(_dpx_users)")]
    check("una base de la 0.9 se migra sin perder usuarios (añade las columnas de contraseña)", r.returncode == 0 and "vieja" in r.stdout and {"pass_salt", "pass_hash", "pass_iter"} <= set(cols), r.stdout + r.stderr)
    proc15, BASE, PORT = start(mdpx); c, _, _ = req("GET", "/api/habitaciones", headers=A(OLD)); check("y su token de API anterior sigue valiendo", c == 200)
    # =================== resúmenes ===================
    sdir = tempfile.mkdtemp(); sdpx = os.path.join(sdir, "pedidos.dpx"); shutil.copy(os.path.join(ROOT, "examples", "pedidos.dpx"), sdpx)
    proc16, BASE, PORT = start(sdpx)
    c, e0, _ = req("GET", "/api/pedidos/summary?group=estado&sum=total"); check("resumen de una tabla vacía: sin filas y totales en cero/vacíos", c == 200 and e0["rows"] == [] and e0["total"]["count"] == 0 and e0["total"]["sum_total"] is None, str(e0))
    for cl, t in [("Ana", 120.5), ("Luis", 45), ("Marta", 99.9), ("Pedro", 15), ("Eva", 300), ("Sol", 75.25)]: req("POST", "/api/pedidos", {"cliente": cl, "total": t})
    for i, to in [(2, "pagado"), (3, "pagado"), (3, "enviado"), (4, "cancelado"), (5, "pagado")]: req("PUT", f"/api/pedidos/{i}", {"estado": to})
    c, d, _ = req("GET", "/api/pedidos/summary?sum=total&avg=total&min=total&max=total")
    check("resumen sin agrupar: recuento, suma, promedio, mínimo y máximo", c == 200 and d["group"] is None and d["rows"] == [d["total"]] and d["total"]["count"] == 6 and abs(d["total"]["sum_total"] - 655.65) < 1e-9 and abs(d["total"]["avg_total"] - 109.275) < 1e-9 and d["total"]["min_total"] == 15 and d["total"]["max_total"] == 300, str(d))
    c, d, _ = req("GET", "/api/pedidos/summary?group=estado&sum=total&order=-sum_total")
    check("agrupar por un enum, ordenado por la suma", [r["estado"] for r in d["rows"]] == ["pagado", "nuevo", "enviado", "cancelado"] and d["rows"][0]["count"] == 2 and abs(d["rows"][0]["sum_total"] - 345) < 1e-9 and sum(r["count"] for r in d["rows"]) == d["total"]["count"], str(d))
    c, d, _ = req("GET", "/api/pedidos/summary?group=estado&order=count"); check("orden por recuento ascendente", [r["count"] for r in d["rows"]] == sorted(r["count"] for r in d["rows"]))
    hoy = time.strftime("%Y-%m-%d", time.gmtime())
    c, d, _ = req("GET", "/api/pedidos/summary?group=creado:month&sum=total"); check("agrupar una fecha por mes", d["by"] == "month" and d["rows"] == [{"creado": hoy[:7], "count": 6, "sum_total": d["rows"][0]["sum_total"]}], str(d))
    c, d, _ = req("GET", "/api/pedidos/summary?group=creado:year"); check("agrupar una fecha por año", d["rows"][0]["creado"] == hoy[:4])
    c, d, _ = req("GET", "/api/pedidos/summary?group=creado:day"); check("agrupar una fecha por día", d["rows"][0]["creado"] == hoy)
    c, d, _ = req("GET", "/api/pedidos/summary?min=creado&max=pagado_en"); check("mínimo y máximo de fechas devuelven la fecha (no un número)", d["total"]["min_creado"] == hoy and d["total"]["max_pagado_en"] == hoy, str(d))
    c, d, _ = req("GET", "/api/pedidos/summary?group=estado&total_gte=50&total_lte=150"); check("respeta los filtros del listado", d["total"]["count"] == 3 and {r["estado"] for r in d["rows"]} == {"nuevo", "enviado"}, str(d))
    c, d, _ = req("GET", "/api/pedidos/summary?group=estado&search=a"); check("respeta la búsqueda", d["total"]["count"] == 3, str(d))
    c, d, _ = req("GET", "/api/pedidos/summary?group=estado&limit=2"); check("limit recorta los grupos pero el total sigue siendo de todo", len(d["rows"]) == 2 and d["total"]["count"] == 6)
    c, d, _ = req("GET", "/api/pedidos/summary?group=cliente&sum=total&order=-sum_total&limit=1"); check("agrupar por un texto", d["rows"][0]["cliente"] == "Eva")
    for what, q in [("campo inexistente", "group=zzz"), ("campo calculado", "group=id%3B%20DROP"), ("sumar un texto", "sum=cliente"), ("granularidad en un campo que no es fecha", "group=estado:month"), ("granularidad inválida", "group=creado:semana"), ("orden por una métrica no pedida", "order=sum_total"), ("filtro inválido", "total_gte=abc"), ("limit=0", "limit=0"), ("demasiadas métricas", "sum=" + ",".join(["total"] * 11)), ("inyección SQL en order", "group=estado&order=count%3B%20DROP%20TABLE%20pedidos")]:
        c, e, _ = req("GET", "/api/pedidos/summary?" + q); check(f"resumen inválido ({what}) → 400", c == 400, str(e))
    c, _, _ = req("GET", "/api/pedidos/summary?group=estado"); check("las tablas siguen intactas tras los intentos de inyección", req("GET", "/api/pedidos?limit=1")[1]["total"] == 6)
    c, e, _ = req("POST", "/api/pedidos/summary", {}); check("POST a /summary → 405", c == 405)
    c, sp, _ = req("GET", "/openapi.json"); op = sp["paths"]["/api/pedidos/summary"]["get"]; check("OpenAPI documenta el resumen", [p["name"] for p in op["parameters"]][:5] == ["group", "sum", "avg", "min", "max"] and "Summary" in sp["components"]["schemas"])
    c, ts, _ = req("GET", "/client.ts"); check("el cliente TypeScript trae summary() y sus tipos", "summary(params: SummaryParams" in ts and "export interface Summary" in ts)
    stdir = tempfile.mkdtemp(); sf = os.path.join(stdir, "t.dpx"); shutil.copy(os.path.join(ROOT, "examples", "tareas.dpx"), sf)
    proc17, BASE, PORT = start(sf)
    for t_, h_ in [("a", True), ("b", True), ("c", False)]: req("POST", "/api/tareas", {"titulo": "tarea " + t_, "hecha": h_, "prioridad": 1 if t_ != "c" else 3})
    c, d, _ = req("GET", "/api/tareas/summary?group=hecha"); check("agrupar por un campo bool devuelve true/false", {(r["hecha"], r["count"]) for r in d["rows"]} == {(True, 2), (False, 1)}, str(d))
    c, d, _ = req("GET", "/api/tareas/summary?group=prioridad&order=-count"); check("agrupar por un entero", d["rows"][0] == {"prioridad": 1, "count": 2})
    cdir = tempfile.mkdtemp(); cf = os.path.join(cdir, "t.dpx"); shutil.copy(os.path.join(ROOT, "examples", "tienda.dpx"), cf)
    proc18, BASE, PORT = start(cf)
    req("POST", "/api/clientes", {"nombre": "Ana"}); req("POST", "/api/clientes", {"nombre": "Luis"}); req("POST", "/api/productos", {"nombre": "Café", "precio": 5})
    for cl in (1, 1, 2): req("POST", "/api/pedidos", {"cliente": cl, "producto": 1, "cantidad": 2})
    c, d, _ = req("GET", "/api/pedidos/summary?group=cliente&sum=cantidad&order=-count"); check("agrupar por una relación devuelve el id y suma una cantidad", d["rows"] == [{"cliente": 1, "count": 2, "sum_cantidad": 4}, {"cliente": 2, "count": 1, "sum_cantidad": 2}], str(d))
    c, e, _ = req("GET", "/api/pedidos/summary?sum=estado"); check("no se puede sumar un enum", c == 400)
    # el resumen respeta los permisos (read)
    pdir = tempfile.mkdtemp(); pf = os.path.join(pdir, "s.dpx"); pdb = os.path.join(pdir, "t.db")
    open(pf, "w", encoding="utf-8").write("roles a\nmodel P { x: text }\nmodel Q {\n x: text\n access { read a }\n}\n")
    V1 = tok(cli("users", "add", "u1", pf, "--role", "a", "--db", pdb).stdout); V2 = tok(cli("users", "add", "u2", pf, "--role", "admin", "--db", pdb).stdout)
    proc21, BASE, PORT = start(pf)
    c, e, _ = req("GET", "/api/pes/summary", headers=A(V1)); check("un rol sin lectura recibe 403 en el resumen", c == 403, str(e))
    c, e, _ = req("GET", "/api/qes/summary", headers=A(V1)); check("un rol con lectura (read a) puede pedir el resumen", c == 200, str(e))
    c, e, _ = req("GET", "/api/pes/summary", headers=A(V2)); check("el admin siempre puede", c == 200)
    c, e, _ = req("GET", "/api/qes/summary"); check("sin sesión el resumen da 401", c == 401)
    # =================== copias de seguridad ===================
    bdir = tempfile.mkdtemp(); bdpx = os.path.join(bdir, "tareas.dpx"); shutil.copy(os.path.join(ROOT, "examples", "tareas.dpx"), bdpx)
    def bcli(*a, **k): return subprocess.run([DPX, *a], capture_output=True, text=True, cwd=bdir, **k)
    r = bcli("backup", "tareas.dpx"); check("backup sin base de datos → error claro", r.returncode == 1 and "no existe la base de datos" in r.stderr, r.stderr)
    proc19, BASE, PORT = start(bdpx)
    for i in range(3): req("POST", "/api/tareas", {"titulo": f"tarea numero {i}"})
    r = bcli("backup", "tareas.dpx", "--db", "t.db"); bk = re.search(r"(backups/t-\d{8}-\d{6}\.db)", r.stdout)
    check("backup con el servidor en marcha: copia en backups/, verificada", r.returncode == 0 and bk and "verificada" in r.stdout, r.stdout + r.stderr)
    con = sqlite3.connect(os.path.join(bdir, bk.group(1))); n = con.execute("select count(*) from tareas").fetchone()[0]; ic = con.execute("pragma integrity_check").fetchone()[0]; con.close()
    check("la copia contiene todos los datos y es íntegra", n == 3 and ic == "ok")
    req("POST", "/api/tareas", {"titulo": "tarea posterior"}); con = sqlite3.connect(os.path.join(bdir, bk.group(1))); check("la copia es una foto: no cambia cuando la base original cambia", con.execute("select count(*) from tareas").fetchone()[0] == 3); con.close()
    r = bcli("backup", "tareas.dpx", "manual.db", "--db", "t.db"); check("backup a un destino explícito", r.returncode == 0 and os.path.exists(os.path.join(bdir, "manual.db")))
    r = bcli("backup", "tareas.dpx", "manual.db", "--db", "t.db"); check("no sobrescribe una copia existente", r.returncode == 1 and "no se sobrescribe" in r.stderr, r.stderr)
    r = bcli("backup", "--check", "manual.db"); check("backup --check verifica una copia", r.returncode == 0 and "íntegra" in r.stdout)
    open(os.path.join(bdir, "roto.db"), "w").write("esto no es sqlite"); r = bcli("backup", "--check", "roto.db"); check("backup --check detecta un archivo corrupto", r.returncode == 1 and "no es una base de datos" in r.stderr, r.stderr)
    for _ in range(3): time.sleep(1.05); bcli("backup", "tareas.dpx", "--db", "t.db", "--keep", "2")
    n_bk = len([f for f in os.listdir(os.path.join(bdir, "backups")) if f.startswith("t-")]); check("--keep conserva solo las copias más recientes", n_bk == 2, str(n_bk))
    proc20, BASE, PORT = start(bdpx, "--backup-every", "0.0006", "--backup-keep", "2")
    time.sleep(6.5); n_bk2 = sorted(f for f in os.listdir(os.path.join(bdir, "backups")) if f.startswith("t-"))
    check("copias automáticas (--backup-every): se hacen solas y se podan a --backup-keep", len(n_bk2) == 2 and all(sqlite3.connect(os.path.join(bdir, "backups", f)).execute("pragma integrity_check").fetchone()[0] == "ok" for f in n_bk2), str(n_bk2))
    r = bcli("backup", "tareas.dpx", "--db", "no-existe.db"); check("--db apunta a otra base de datos", r.returncode == 1)
    # =================== guía para IA ===================
    r = cli("prompt"); guide = open(os.path.join(ROOT, "docs", "PARA_IA.md"), encoding="utf-8").read()
    check("dpx prompt imprime exactamente docs/PARA_IA.md", r.returncode == 0 and r.stdout == guide)
    blocks = re.findall(r"```dpx\n(.*?)```", guide, re.S)
    results = [json.loads(cli("check", "-", "--json", "--name", f"guia{i}.dpx", input=b).stdout)["ok"] for i, b in enumerate(blocks)]
    check(f"los {len(blocks)} ejemplos de la guía para IA son .dpx válidos", len(blocks) >= 5 and all(results), str(results))
    check("la guía advierte lo que NO existe y los errores frecuentes", "Lo que NO existe" in guide and "Errores frecuentes" in guide and "Resumen" in guide)
    # =================== v0.11: on_delete, rutas anidadas, funciones, filtros y print UI ===================
    print("-- v0.11: on_delete, rutas anidadas, funciones y UX")
    v11dir = tempfile.mkdtemp()
    v11dpx = os.path.join(v11dir, "rel.dpx")
    open(v11dpx, "w", encoding="utf-8").write('''app Relaciones
db "rel.db"
model Cliente {
  nombre: text required
}
model Factura {
  cliente: ref Cliente required on_delete cascade
  emitida: date required
  vence:   date required
  nota:    text
  dias:    int = days_between(emitida, vence)
  nota_l:  text = trim(coalesce(nota, "sin nota"))
  es_pdf:  bool = endswith(nota_l, ".pdf")
  marca:   text = now()
}
model Auditor {
  nombre: text required
  factura_ref: ref Factura on_delete set_null
}
model Pago {
  origen:  ref Cliente required on_delete restrict
  destino: ref Cliente required on_delete restrict
  monto:   decimal required
}
''')
    proc21, BASE, PORT = start(v11dpx)
    c, sc, _ = req("GET", "/_schema")
    cl_m = [x for x in sc["models"] if x["name"] == "Cliente"][0]
    check("esquema incluye children y onDelete", c == 200 and any(ch["route"] == "facturas" and ch["onDelete"] == "cascade" for ch in cl_m["children"]), str(cl_m.get("children")))
    c, cl1, _ = req("POST", "/api/clientes", {"nombre": "Acme"})
    c, cl2, _ = req("POST", "/api/clientes", {"nombre": "Beta"})
    c, f1, _ = req("POST", "/api/facturas", {"cliente": cl1["id"], "emitida": "2026-01-01", "vence": "2026-01-31", "nota": "  contrato.pdf  "})
    check("v0.11 funciones days_between, coalesce, trim, endswith, now", c == 201 and f1["dias"] == 30 and f1["nota_l"] == "contrato.pdf" and f1["es_pdf"] is True and f1["marca"].endswith("Z"), str(f1))
    c, f2, _ = req("POST", "/api/facturas", {"cliente": cl1["id"], "emitida": "2026-02-01", "vence": "2026-02-11"})
    check("coalesce devuelve valor por defecto cuando el campo es null", c == 201 and f2["nota_l"] == "sin nota" and f2["dias"] == 10, str(f2))
    c, au1, _ = req("POST", "/api/auditores", {"nombre": "Aud1", "factura_ref": f1["id"]})
    c, pg1, _ = req("POST", "/api/pagos", {"origen": cl1["id"], "destino": cl2["id"], "monto": 50})
    c, rels, _ = req("GET", f"/api/clientes/{cl1['id']}/facturas")
    check("ruta anidada GET /api/clientes/<id>/facturas", c == 200 and rels["total"] == 2, str(rels))
    c, rel_amb, _ = req("GET", f"/api/clientes/{cl1['id']}/pagos")
    check("ruta anidada ambigua pide ?via=", c == 400 and "via=" in rel_amb["error"]["message"], str(rel_amb))
    c, rel_via, _ = req("GET", f"/api/clientes/{cl1['id']}/pagos?via=origen")
    check("ruta anidada con ?via=origen funciona", c == 200 and rel_via["total"] == 1, str(rel_via))
    c, rel_404, _ = req("GET", "/api/clientes/9999/facturas")
    check("ruta anidada padre inexistente → 404", c == 404)
    c, rel_bad, _ = req("GET", f"/api/clientes/{cl1['id']}/auditores")
    check("ruta anidada sin relación → 404", c == 404)
    c, oa, _ = req("GET", "/openapi.json")
    check("OpenAPI documenta rutas anidadas", c == 200 and "/api/clientes/{id}/facturas" in oa["paths"])
    # restrict bloquea borrado de Cliente 1 (Pago depende) y revierte transacción (no borra Facturas ni set_null Auditor)
    c, del_err, _ = req("DELETE", f"/api/clientes/{cl1['id']}")
    check("on_delete restrict impide borrar y muestra modelo dependiente", c == 409 and "Pago" in del_err["error"]["message"], str(del_err))
    c, chk_f, _ = req("GET", f"/api/facturas/{f1['id']}")
    check("rollback atómico tras fallo de restrict: facturas siguen intactas", c == 200, str(chk_f))
    # Borramos el pago y ahora DELETE Cliente 1 hace cascade en Facturas y set_null en Auditor
    c, _, _ = req("DELETE", f"/api/pagos/{pg1['id']}")
    check("borrar Pago devuelve 204", c == 204)
    c, _, _ = req("DELETE", f"/api/clientes/{cl1['id']}")
    check("on_delete cascade + set_null borran Cliente y Facturas", c == 204)
    c, f_gone, _ = req("GET", f"/api/facturas/{f1['id']}")
    check("on_delete cascade eliminó Factura hija", c == 404)
    c, au_after, _ = req("GET", f"/api/auditores/{au1['id']}")
    check("on_delete set_null puso factura_ref en null", c == 200 and au_after["factura_ref"] is None, str(au_after))
    c, ui_html, _ = req("GET", "/")
    check("panel incluye Filtros, Imprimir y @media print y dice .dpx", c == 200 and "id=\"fbar\"" in ui_html and "Imprimir" in ui_html and "@media print" in ui_html and "desde el .dpx" in ui_html)
    # Comprobar estado HTTP 401 correcto (no 401 OK)
    import http.client
    v11auth = os.path.join(v11dir, "auth.dpx")
    shutil.copy(os.path.join(ROOT, "examples", "hotel.dpx"), v11auth)
    proc22, _, P22 = start(v11auth, "--token", "0123456789abcdef0123456789abcdef")
    conn = http.client.HTTPConnection("127.0.0.1", P22, timeout=5)
    conn.request("GET", "/api/habitaciones")
    resp = conn.getresponse(); resp.read(); conn.close()
    check("HTTP reason phrase para 401 es Unauthorized", resp.status == 401 and resp.reason == "Unauthorized", f"{resp.status} {resp.reason}")
    # =================== v0.12: fmt, lsp, studio y ask ===================
    print("-- v0.12: fmt, lsp, studio y ask")
    v12dir = tempfile.mkdtemp()
    messy = os.path.join(v12dir, "messy.dpx")
    open(messy, "w", encoding="utf-8").write('# Comentario inicial\nmodel Cliente{nombre:text required}\nmodel Pedido{cliente:ref Cliente required on_delete cascade estado:enum("nuevo","en curso") default "nuevo" flow estado{nuevo->"en curso"}}\n')
    r = cli("fmt", messy, "--check")
    check("dpx fmt --check detecta archivo sin formatear", r.returncode == 1)
    r = cli("fmt", messy, "--write")
    check("dpx fmt --write formatea y valida round-trip", r.returncode == 0, r.stderr)
    r = cli("fmt", messy, "--check")
    check("dpx fmt es idempotente (--check devuelve 0 tras formatear)", r.returncode == 0, r.stderr)
    fmt_txt = open(messy, encoding="utf-8").read()
    check("dpx fmt conserva comentarios iniciales y on_delete cascade", "# Comentario inicial" in fmt_txt and "on_delete cascade" in fmt_txt and '"en curso"' in fmt_txt, fmt_txt)
    r = cli("check", messy)
    check("archivo formateado pasa dpx check", r.returncode == 0, r.stderr)
    # LSP stdio JSON-RPC 2.0
    def lsp_frame(obj):
        b = json.dumps(obj).encode("utf-8")
        return f"Content-Length: {len(b)}\r\n\r\n".encode("ascii") + b
    def read_lsp(raw_bytes):
        msgs = []; i = 0
        while i < len(raw_bytes):
            end = raw_bytes.find(b"\r\n\r\n", i)
            if end < 0: break
            hdr = raw_bytes[i:end].decode("ascii")
            cl = int(re.search(r"Content-Length:\s*(\d+)", hdr, re.I).group(1))
            body = raw_bytes[end+4:end+4+cl]
            msgs.append(json.loads(body.decode("utf-8")))
            i = end + 4 + cl
        return msgs
    lsp_doc = "model Cliente {\n  nombre: text\n}\nmodel Pedido {\n  cliente: ref Cliente\n}\n"
    lsp_bad = "model Mal {\n  x: txt\n}\n"
    lsp_in = b"".join([
        lsp_frame({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {}}),
        lsp_frame({"jsonrpc": "2.0", "method": "initialized", "params": {}}),
        lsp_frame({"jsonrpc": "2.0", "method": "textDocument/didOpen", "params": {"textDocument": {"uri": "file:///a.dpx", "languageId": "detoprox", "version": 1, "text": lsp_bad}}}),
        lsp_frame({"jsonrpc": "2.0", "method": "textDocument/didChange", "params": {"textDocument": {"uri": "file:///a.dpx", "version": 2}, "contentChanges": [{"text": lsp_doc}]}}),
        lsp_frame({"jsonrpc": "2.0", "id": 2, "method": "textDocument/hover", "params": {"textDocument": {"uri": "file:///a.dpx"}, "position": {"line": 4, "character": 12}}}),
        lsp_frame({"jsonrpc": "2.0", "id": 3, "method": "textDocument/definition", "params": {"textDocument": {"uri": "file:///a.dpx"}, "position": {"line": 4, "character": 16}}}),
        lsp_frame({"jsonrpc": "2.0", "id": 4, "method": "textDocument/completion", "params": {"textDocument": {"uri": "file:///a.dpx"}, "position": {"line": 4, "character": 15}}}),
        lsp_frame({"jsonrpc": "2.0", "id": 5, "method": "textDocument/formatting", "params": {"textDocument": {"uri": "file:///a.dpx"}}}),
        lsp_frame({"jsonrpc": "2.0", "id": 6, "method": "shutdown", "params": {}}),
        lsp_frame({"jsonrpc": "2.0", "method": "exit", "params": {}}),
    ])
    lr = subprocess.run([DPX, "lsp"], input=lsp_in, capture_output=True, timeout=10)
    lmsgs = read_lsp(lr.stdout)
    check("dpx lsp exit limpio (código 0)", lr.returncode == 0, lr.stderr.decode(errors="ignore"))
    init_r = [m for m in lmsgs if m.get("id") == 1][0]
    diags_r = [m for m in lmsgs if m.get("method") == "textDocument/publishDiagnostics"]
    hover_r = [m for m in lmsgs if m.get("id") == 2][0]
    def_r = [m for m in lmsgs if m.get("id") == 3][0]
    comp_r = [m for m in lmsgs if m.get("id") == 4][0]
    fmt_r = [m for m in lmsgs if m.get("id") == 5][0]
    check("LSP initialize reporta capacidades", init_r["result"]["capabilities"]["definitionProvider"] is True and init_r["result"]["capabilities"]["documentFormattingProvider"] is True)
    check("LSP publica diagnóstico para error y lo limpia al corregir", len(diags_r) >= 2 and len(diags_r[0]["params"]["diagnostics"]) == 1 and "text" in diags_r[0]["params"]["diagnostics"][0]["message"] and len(diags_r[1]["params"]["diagnostics"]) == 0, str(diags_r))
    check("LSP hover explica 'ref'", hover_r["result"] and "ref Modelo" in hover_r["result"]["contents"]["value"], str(hover_r))
    check("LSP definition salta a 'model Cliente'", def_r["result"] and def_r["result"]["range"]["start"]["line"] == 0, str(def_r))
    check("LSP completion sugiere Cliente tras 'ref '", any(it["label"] == "Cliente" for it in comp_r["result"]), str(comp_r))
    check("LSP formatting devuelve TextEdit válido", len(fmt_r["result"]) == 1 and "app App" in fmt_r["result"][0]["newText"], str(fmt_r))
    # Studio deshabilitado por defecto en `dpx run`
    c_off, _, _ = req("GET", "/studio")
    check("Studio devuelve 404 en modo normal (sin --studio)", c_off == 404)
    # Studio habilitado con protección CSRF y admin auth
    st12 = os.path.join(v12dir, "st.dpx")
    shutil.copy(messy, st12)
    proc_st, BASE, PORT = start(st12, "--studio")
    # Reemplazar proceso con --studio explícito (start usa `dpx run`)
    proc_st.terminate(); proc_st.wait(3)
    s_ = socket.socket(); s_.bind(("127.0.0.1", 0)); P_ST = s_.getsockname()[1]; s_.close()
    BASE = f"http://127.0.0.1:{P_ST}"
    proc_st = subprocess.Popen([DPX, "studio", st12, "--port", str(P_ST), "--db", os.path.join(v12dir, "st.db")], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    extra.append(proc_st)
    for _ in range(50):
        try: urllib.request.urlopen(BASE + "/health", timeout=1); break
        except Exception: time.sleep(0.1)
    c, st_html, _ = req("GET", "/studio")
    check("dpx studio sirve /studio HTML", c == 200 and "Detoprox Studio" in st_html)
    c, _, _ = req("GET", "/_studio/source")
    check("Studio CSRF: sin cabecera X-DPX-Studio devuelve 403", c == 403)
    SH = {"X-DPX-Studio": "1"}
    c, sj, _ = req("GET", "/_studio/source", headers=SH)
    check("Studio /_studio/source lee el .dpx", c == 200 and "model Cliente" in sj["source"], str(sj))
    c, chk_ok, _ = req("POST", "/_studio/check", {"source": "model A { x: txt }"}, headers=SH)
    check("Studio /_studio/check detecta error y sugerencia", c == 200 and chk_ok["ok"] is False and chk_ok["diagnostics"][0]["suggestion"] == "text", str(chk_ok))
    c, fj, _ = req("POST", "/_studio/fmt", {"source": "model A{x:text}"}, headers=SH)
    check("Studio /_studio/fmt formatea código", c == 200 and "model A {" in fj["source"], str(fj))
    v_before = req("GET", "/_status")[1]["version"]
    new_src = sj["source"] + "\nmodel Nota {\n  texto: text required\n}\n"
    c, sv, _ = req("POST", "/_studio/save", {"source": new_src}, headers=SH)
    check("Studio /_studio/save guarda y recarga en vivo", c == 200 and sv["version"] > v_before, str(sv))
    c, sc_new, _ = req("GET", "/_schema")
    check("modelo guardado desde Studio aparece activo en /_schema", any(m["name"] == "Nota" for m in sc_new["models"]))
    # Studio con autenticación exige admin
    st_auth = os.path.join(v12dir, "sta.dpx")
    open(st_auth, "w", encoding="utf-8").write("roles lector\nmodel Item {\n  nombre: text\n  access {\n    read any\n  }\n}\n")
    r_ua = cli("users", "add", "lec", st_auth, "--role", "lector", "--db", os.path.join(v12dir, "sta.db"))
    m_lt = re.search(r"([0-9a-f]{64})", r_ua.stdout)
    LEC_TOK = m_lt.group(1)
    ADM_TOK = "fedcba9876543210fedcba9876543210"
    s2 = socket.socket(); s2.bind(("127.0.0.1", 0)); P_STA = s2.getsockname()[1]; s2.close()
    BASE = f"http://127.0.0.1:{P_STA}"
    proc_sta = subprocess.Popen([DPX, "studio", st_auth, "--port", str(P_STA), "--db", os.path.join(v12dir, "sta.db"), "--token", ADM_TOK], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    extra.append(proc_sta)
    for _ in range(50):
        try: urllib.request.urlopen(BASE + "/health", timeout=1); break
        except Exception: time.sleep(0.1)
    c, _, _ = req("GET", "/_studio/source", headers=SH)
    check("Studio con auth sin token → 401", c == 401)
    c, _, _ = req("GET", "/_studio/source", headers={**SH, "Authorization": "Bearer " + LEC_TOK})
    check("Studio con rol no-admin → 403", c == 403)
    c, _, _ = req("GET", "/_studio/source", headers={**SH, "Authorization": "Bearer " + ADM_TOK})
    check("Studio con admin → 200", c == 200)
    # dpx ask sin clave devuelve código 2; con servidor mock OpenAI-compatible autocorrige intento 1 → 2
    env_nokey = dict(os.environ); env_nokey.pop("DPX_AI_KEY", None); env_nokey.pop("DPX_AI_URL", None)
    r_nk = subprocess.run([DPX, "ask", "app de tareas"], capture_output=True, text=True, env=env_nokey)
    check("dpx ask sin DPX_AI_KEY sale con código 2 y explica dpx prompt", r_nk.returncode == 2 and "DPX_AI_KEY" in r_nk.stderr and "dpx prompt" in r_nk.stderr, r_nk.stderr)
    import http.server, threading
    mock_calls = []
    class MockAI(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a): pass
        def do_POST(self):
            ln = int(self.headers.get("Content-Length", "0"))
            body = json.loads(self.rfile.read(ln).decode("utf-8"))
            mock_calls.append(body)
            if len(mock_calls) == 1:
                reply_txt = "```dpx\nmodel Tarea {\n  titulo: txt\n}\n```"
            else:
                reply_txt = "```dpx\napp MockTareas\ndb \"mock.db\"\nmodel Tarea {\n  titulo: text required\n}\n```"
            out = json.dumps({"choices": [{"message": {"content": reply_txt}}]}).encode("utf-8")
            self.send_response(200); self.send_header("Content-Type", "application/json"); self.send_header("Content-Length", str(len(out))); self.end_headers(); self.wfile.write(out)
    msrv = http.server.HTTPServer(("127.0.0.1", 0), MockAI)
    mport = msrv.server_address[1]
    mt = threading.Thread(target=msrv.serve_forever, daemon=True); mt.start()
    try:
        env_ai = dict(os.environ); env_ai["DPX_AI_URL"] = f"http://127.0.0.1:{mport}/v1/chat/completions"; env_ai["DPX_AI_KEY"] = "test-key"
        ask_out = os.path.join(v12dir, "gen.dpx")
        r_ai = subprocess.run([DPX, "ask", "lista de tareas", "-o", ask_out], capture_output=True, text=True, env=env_ai)
        check("dpx ask autocorrige error de parseo del intento 1 al 2", r_ai.returncode == 0 and len(mock_calls) == 2 and os.path.exists(ask_out) and "2 intento(s)" in r_ai.stderr, r_ai.stderr)
        check("dpx ask envía el error exacto de Detoprox al reintentar", any("¿quisiste decir 'text'?" in m["content"] for m in mock_calls[1]["messages"]), str(mock_calls[1]["messages"]))
        check("archivo generado por dpx ask pasa dpx check", cli("check", ask_out).returncode == 0)
    finally:
        msrv.shutdown(); msrv.server_close()
    # =================== v1.0.0: auditoría, trust-proxy, caducidad tokens, /_password, private-schema, CORS, plantillas y SDK TS ===================
    print("-- v1.0.0: auditoría, seguridad avanzada, plantillas y SDK TypeScript")
    v10dir = tempfile.mkdtemp()
    v10dpx = os.path.join(v10dir, "fac.dpx")
    shutil.copy(os.path.join(ROOT, "examples", "facturacion.dpx"), v10dpx)
    v10db = os.path.join(v10dir, "fac.db")
    r = cli("new", "clinica", os.path.join(v10dir, "cli.dpx"))
    check("dpx new clinica funciona y pasa check", r.returncode == 0 and cli("check", os.path.join(v10dir, "cli.dpx")).returncode == 0, r.stderr)
    r = cli("new", "facturacion", os.path.join(v10dir, "f2.dpx"))
    check("dpx new facturacion funciona y pasa check", r.returncode == 0 and cli("check", os.path.join(v10dir, "f2.dpx")).returncode == 0, r.stderr)
    check("ejemplo clinica.dpx es válido", cli("check", os.path.join(ROOT, "examples", "clinica.dpx")).returncode == 0)
    check("ejemplo facturacion.dpx es válido", cli("check", os.path.join(ROOT, "examples", "facturacion.dpx")).returncode == 0)
    # Usuarios: ventas (normal), gerencia (normal), adm (admin), y token con caducidad corta
    r_v = cli("users", "add", "vta", v10dpx, "--role", "ventas", "--db", v10db)
    VTA_TOK = re.search(r"([0-9a-f]{64})", r_v.stdout).group(1)
    r_a = cli("users", "add", "adm", v10dpx, "--role", "admin", "--db", v10db)
    ADM10 = re.search(r"([0-9a-f]{64})", r_a.stdout).group(1)
    r_e = cli("users", "add", "temp", v10dpx, "--role", "ventas", "--db", v10db, "--expires-days", "0.00001")
    TEMP_TOK = re.search(r"([0-9a-f]{64})", r_e.stdout).group(1)
    cli("users", "passwd", "vta", v10dpx, "--db", v10db, input="clave_ventas_123\n")
    ul = cli("users", "list", v10dpx, "--db", v10db)
    check("users list muestra columna CADUCA", "CADUCA" in ul.stdout and "nunca" in ul.stdout, ul.stdout)
    time.sleep(2.1)
    ul2 = cli("users", "list", v10dpx, "--db", v10db)
    check("users list marca token caducado como EXPIRADO", "EXPIRADO" in ul2.stdout, ul2.stdout)
    # Servidor con --trust-proxy, --private-schema y --cors
    s10 = socket.socket(); s10.bind(("127.0.0.1", 0)); P10 = s10.getsockname()[1]; s10.close()
    BASE = f"http://127.0.0.1:{P10}"
    proc10 = subprocess.Popen([DPX, "run", v10dpx, "--port", str(P10), "--db", v10db, "--trust-proxy", "--private-schema", "--cors", "https://app.ejemplo.com"],
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    extra.append(proc10)
    for _ in range(50):
        try: urllib.request.urlopen(BASE + "/health", timeout=1); break
        except Exception: time.sleep(0.1)
    # --private-schema protege /_schema, /openapi.json, /client.ts
    for sp in ("/_schema", "/openapi.json", "/client.ts"):
        c, _, _ = req("GET", sp)
        check(f"--private-schema protege {sp} sin sesión (401)", c == 401)
    c, _, hdrs = req("GET", "/_schema", headers={"Authorization": "Bearer " + ADM10})
    check("--private-schema permite /_schema con auth y --cors devuelve origen + Vary", c == 200 and hdrs["Access-Control-Allow-Origin"] == "https://app.ejemplo.com" and hdrs["Vary"] == "Origin", str(dict(hdrs)))
    # Token caducado -> 401
    c, _, _ = req("GET", "/api/clientes", headers={"Authorization": "Bearer " + TEMP_TOK})
    check("token de API expirado devuelve 401", c == 401)
    # --trust-proxy usa X-Forwarded-For para auditoría y rate limit
    c, _, _ = req("POST", "/_login", {"user": "vta", "password": "mal"}, headers={"X-Forwarded-For": "203.0.113.55, 10.0.0.1"})
    check("login fallido con X-Forwarded-For → 401", c == 401)
    c, lj, _ = req("POST", "/_login", {"user": "vta", "password": "clave_ventas_123"}, headers={"X-Forwarded-For": "203.0.113.55"})
    check("login correcto con X-Forwarded-For → 200", c == 200 and lj["name"] == "vta", str(lj))
    SES_TOK = lj["token"]
    # POST /_password (autoservicio)
    c, _, _ = req("POST", "/_password", {"currentPassword": "mala", "newPassword": "nueva_clave_segura"}, headers={"Authorization": "Bearer " + SES_TOK})
    check("POST /_password rechaza contraseña actual incorrecta (401)", c == 401)
    c, _, _ = req("POST", "/_password", {"currentPassword": "clave_ventas_123", "newPassword": "corta"}, headers={"Authorization": "Bearer " + SES_TOK})
    check("POST /_password rechaza contraseña corta (422)", c == 422)
    c, pwj, _ = req("POST", "/_password", {"currentPassword": "clave_ventas_123", "newPassword": "clave_ventas_nueva_456"}, headers={"Authorization": "Bearer " + SES_TOK})
    check("POST /_password cambia contraseña y devuelve nueva sesión", c == 200 and pwj["token"] != SES_TOK, str(pwj))
    c, _, _ = req("GET", "/_me", headers={"Authorization": "Bearer " + SES_TOK})
    check("sesión anterior invalidada tras /_password", c == 401)
    SES_TOK = pwj["token"]
    c, _, _ = req("GET", "/_me", headers={"Authorization": "Bearer " + SES_TOK})
    check("nueva sesión válida tras /_password", c == 200)
    # CRUD + transition + audit
    VH = {"Authorization": "Bearer " + SES_TOK}
    AH = {"Authorization": "Bearer " + ADM10}
    c, cl1, _ = req("POST", "/api/clientes", {"nombre": "Soluciones SA"}, headers=VH)
    check("crear Cliente en facturacion", c == 201, str(cl1))
    c, fac1, _ = req("POST", "/api/facturas", {"cliente": cl1["id"], "numero": "F-001", "emitida": "2026-01-01", "vence": "2026-01-31", "subtotal": 100}, headers=VH)
    check("crear Factura calcula plazo, impuesto y total", c == 201 and fac1["plazo_dias"] == 30 and fac1["impuesto"] == 18 and fac1["total"] == 118, str(fac1))
    c, fac_up, _ = req("PUT", f"/api/facturas/{fac1['id']}", {"estado": "emitida"}, headers=VH)
    check("transición Factura borrador → emitida", c == 200 and fac_up["estado"] == "emitida", str(fac_up))
    c, _, _ = req("GET", "/api/_audit", headers=VH)
    check("rol no-admin recibe 403 en /api/_audit", c == 403)
    c, aud, _ = req("GET", "/api/_audit?limit=50", headers=AH)
    acts = {x["action"] for x in aud["data"]}
    check("GET /api/_audit registra login_failed, login, password_change, create, transition", c == 200 and {"login_failed", "login", "password_change", "create", "transition"}.issubset(acts), str(acts))
    check("--trust-proxy guardó la IP real 203.0.113.55 en auditoría", any(x["action"] == "login" and x["ip"] == "203.0.113.55" for x in aud["data"]), str(aud["data"][:5]))
    r_aud = cli("audit", v10dpx, "--db", v10db, "--action", "transition", "--json")
    check("dpx audit --action transition --json funciona", r_aud.returncode == 0 and json.loads(r_aud.stdout)["total"] >= 1, r_aud.stdout + r_aud.stderr)
    # Test de ignorar X-Forwarded-For cuando NO se pasa --trust-proxy
    s10b = socket.socket(); s10b.bind(("127.0.0.1", 0)); P10B = s10b.getsockname()[1]; s10b.close()
    BASE = f"http://127.0.0.1:{P10B}"
    proc10b = subprocess.Popen([DPX, "run", v10dpx, "--port", str(P10B), "--db", v10db], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    extra.append(proc10b)
    for _ in range(50):
        try: urllib.request.urlopen(BASE + "/health", timeout=1); break
        except Exception: time.sleep(0.1)
    req("POST", "/_login", {"user": "vta", "password": "clave_ventas_nueva_456"}, headers={"X-Forwarded-For": "198.51.100.77"})
    c, aud_b, _ = req("GET", "/api/_audit?limit=1", headers=AH)
    check("sin --trust-proxy se ignora X-Forwarded-For (IP es 127.0.0.1)", c == 200 and aud_b["data"][0]["ip"] == "127.0.0.1", str(aud_b))
    # Node 22 TypeScript SDK + React hooks.ts verification
    node_bin = shutil.which("node")
    if node_bin and subprocess.run([node_bin, "-e", "process.exit(+process.versions.node.split('.')[0] >= 22 ? 0 : 1)"]).returncode == 0:
        tsdir = os.path.join(v10dir, "ts_test")
        os.makedirs(os.path.join(tsdir, "node_modules", "react"), exist_ok=True)
        cli("ts", v10dpx, "-o", os.path.join(tsdir, "client.ts"))
        shutil.copy(os.path.join(ROOT, "clients", "typescript", "hooks.ts"), os.path.join(tsdir, "hooks.ts"))
        open(os.path.join(tsdir, "node_modules", "react", "package.json"), "w").write('{"name":"react","main":"index.js","type":"module"}')
        open(os.path.join(tsdir, "node_modules", "react", "index.js"), "w").write('export function useState(v){return [v,()=>{}]} export function useCallback(f){return f} export function useEffect(f){f()}\n')
        open(os.path.join(tsdir, "run.ts"), "w", encoding="utf-8").write(f'''
import assert from "node:assert/strict";
import {{ DetoproxClient }} from "./client.ts";
import {{ withQuery, useDetoproxQuery, useDetoproxMutation }} from "./hooks.ts";
const c = new DetoproxClient("{BASE}");
const ses = await c.login("vta", "clave_ventas_nueva_456");
assert.equal(ses.name, "vta");
const cl = await c.clientes.create({{ nombre: "Cliente TS" }});
const fac = await c.facturas.create({{ cliente: cl.id, numero: "F-TS-1", emitida: "2026-02-01", vence: "2026-02-11", subtotal: 50 }});
const rel = await c.clientes.listRelated(cl.id, "facturas");
assert.equal(rel.total, 1);
assert.equal(rel.data[0].numero, "F-TS-1");
const adm = new DetoproxClient("{BASE}", {{ token: "{ADM10}" }});
const aud = await adm.audit({{ limit: 10 }});
assert.ok(aud.total >= 1);
await c.logout();
assert.equal(c.token, "");
assert.equal(withQuery("/api/clientes", {{ limit: 5 }}), "/api/clientes?limit=5");
const q = useDetoproxQuery(adm, "/api/clientes");
assert.equal(typeof q.refetch, "function");
const m = useDetoproxMutation(adm, "POST", "/api/clientes");
assert.equal(typeof m.mutate, "function");
console.log("TS_OK");
''')
        rt = subprocess.run([node_bin, "--experimental-strip-types", "run.ts"], cwd=tsdir, capture_output=True, text=True)
        check("Node 22 ejecuta client.ts (login/listRelated/audit/logout) y hooks.ts sin errores", rt.returncode == 0 and "TS_OK" in rt.stdout, rt.stdout + rt.stderr)
    # Comprobar header de seguridad en /health y /
    c, _, h_ui = req("GET", "/")
    check("cabeceras de seguridad X-Frame-Options y Referrer-Policy presentes", c == 200 and h_ui["X-Frame-Options"] == "SAMEORIGIN" and h_ui["Referrer-Policy"] == "same-origin")
    check("panel incluye botones Auditoría y Contraseña", "Auditoría" in req("GET", "/")[1] and "Contraseña" in req("GET", "/")[1])

    # =================== v1.2.0: owner/own, require, child_*, max_*, auto-índices ===================
    print("-- v1.2.0: owner/own, require, child_count/sum, max_count/sum e índices")
    v12bdir = tempfile.mkdtemp()
    v12bdpx = os.path.join(v12bdir, "crm.dpx")
    v12bdb = os.path.join(v12bdir, "t.db")
    open(v12bdpx, "w", encoding="utf-8").write('''app CrmV12
db "t.db"
roles vend, gerente
model Cuenta {
  nombre: text required
  owner_u: text owner
  estado: enum("abierta", "cerrada", "archivada") default "abierta"
  motivo: text
  n_lineas: int = child_count(Linea)
  total_lineas: decimal = child_sum(Linea, importe)
  flow estado {
    abierta -> cerrada, archivada
    cerrada -> archivada
    on cerrada require total_lineas > 0 message "Agrega al menos una linea con importe"
    on cerrada -> archivada require motivo != null and motivo != "" message "Motivo requerido para archivar"
  }
  access {
    read gerente
    read own vend
    create vend, gerente
    update own vend
    update gerente
    delete own vend
  }
}
model Linea {
  cuenta: ref Cuenta required on_delete cascade
  desc: text required
  importe: decimal required min(1)
  estado: enum("activo", "cancelado") default "activo"
  owner_u: text required owner
  max_count 2 per cuenta ignoring estado cancelado message "Máximo 2 lineas activas por cuenta"
  max_sum importe, 100 per cuenta ignoring estado cancelado message "Máximo 100 por cuenta"
  access {
    read gerente
    read own vend
    create vend, gerente
    update own vend
    update gerente
    delete own vend
  }
}
''')
    check("v1.2.0 check OK", cli("check", v12bdpx).returncode == 0)
    # Usuarios ana (vend), luis (vend), ger (gerente), root (admin)
    for uname, urole, upw in (("ana", "vend", "clave_ana_1234"), ("luis", "vend", "clave_luis_1234"), ("ger", "gerente", "clave_gere_1234"), ("root", "admin", "clave_root_1234")):
        ru = cli("users", "add", uname, v12bdpx, "--role", urole, "--db", v12bdb)
        rp = cli("users", "passwd", uname, v12bdpx, "--db", v12bdb, input=upw + "\n")
        check(f"v1.2.0 usuario {uname} creado", ru.returncode == 0 and rp.returncode == 0, ru.stdout + ru.stderr + rp.stdout + rp.stderr)
    proc12, BASE, PORT = start(v12bdpx)
    def login_tok(u, pw):
        cc, jj, _ = req("POST", "/_login", {"user": u, "password": pw})
        assert cc == 200, (u, cc, jj)
        return {"Authorization": "Bearer " + jj["token"]}
    HANA = login_tok("ana", "clave_ana_1234")
    HLUIS = login_tok("luis", "clave_luis_1234")
    HGER = login_tok("ger", "clave_gere_1234")
    HROOT = login_tok("root", "clave_root_1234")
    # Auto-índice en columna ref
    import sqlite3
    con12 = sqlite3.connect(v12bdb)
    idxs = {r[1] for r in con12.execute("PRAGMA index_list('lineas')").fetchall()}
    con12.close()
    check("v1.2.0 auto-índice ix_lineas_cuenta creado en SQLite", "ix_lineas_cuenta" in idxs, str(idxs))
    # /_me expone ownerField y ownOnly
    c, me_ana, _ = req("GET", "/_me", headers=HANA)
    cm_ana = me_ana["can"]["cuentas"]
    check("v1.2.0 /_me expone ownerField y ownOnly", c == 200 and cm_ana["ownerField"] == "owner_u" and set(cm_ana["ownOnly"]) == {"read", "update", "delete"}, str(cm_ana))
    c, me_ger, _ = req("GET", "/_me", headers=HGER)
    cm_ger = me_ger["can"]["cuentas"]
    check("v1.2.0 /_me gerente no tiene ownOnly", c == 200 and cm_ger.get("ownOnly", []) == [], str(cm_ger))
    # Auto-asignación y anti-spoofing de owner
    c, ca, _ = req("POST", "/api/cuentas", {"nombre": "Cuenta Ana"}, headers=HANA)
    check("v1.2.0 POST auto-asigna owner a usuario actual", c == 201 and ca["owner_u"] == "ana" and ca["n_lineas"] == 0 and ca["total_lineas"] == 0, str(ca))
    c, spo, _ = req("POST", "/api/cuentas", {"nombre": "Falsa", "owner_u": "luis"}, headers=HANA)
    check("v1.2.0 POST no-admin con owner ajeno → 403", c == 403, str((c, spo)))
    c, cluis, _ = req("POST", "/api/cuentas", {"nombre": "Cuenta Luis"}, headers=HLUIS)
    check("v1.2.0 POST de luis auto-asigna owner_u=luis", c == 201 and cluis["owner_u"] == "luis", str(cluis))
    # admin sí puede asignar y reasignar owner
    c, cadmin, _ = req("POST", "/api/cuentas", {"nombre": "De Ana por Admin", "owner_u": "ana"}, headers=HROOT)
    check("v1.2.0 admin puede asignar owner en POST", c == 201 and cadmin["owner_u"] == "ana", str(cadmin))
    c, cadmin2, _ = req("PUT", f"/api/cuentas/{cadmin['id']}", {"owner_u": "luis"}, headers=HROOT)
    check("v1.2.0 admin puede reasignar owner en PUT", c == 200 and cadmin2["owner_u"] == "luis", str(cadmin2))
    # Lectura/edición/borrado propio vs ajeno
    c, la, _ = req("GET", "/api/cuentas", headers=HANA)
    check("v1.2.0 list con read own solo devuelve registros propios", c == 200 and la["total"] == 1 and la["data"][0]["id"] == ca["id"], str(la))
    c, lg, _ = req("GET", "/api/cuentas", headers=HGER)
    check("v1.2.0 list gerente ve todas las cuentas", c == 200 and lg["total"] == 3, str(lg))
    c, sum_a, _ = req("GET", "/api/cuentas/summary", headers=HANA)
    check("v1.2.0 summary respeta read own", c == 200 and sum_a["total"]["count"] == 1, str(sum_a))
    c, csv_a, _ = req("GET", "/api/cuentas?format=csv", headers=HANA)
    check("v1.2.0 export CSV respeta read own", c == 200 and "Cuenta Ana" in csv_a and "Cuenta Luis" not in csv_a, csv_a)
    c, _, _ = req("GET", f"/api/cuentas/{cluis['id']}", headers=HANA)
    check("v1.2.0 GET de registro ajeno → 403", c == 403)
    c, _, _ = req("PUT", f"/api/cuentas/{cluis['id']}", {"nombre": "X"}, headers=HANA)
    check("v1.2.0 PUT de registro ajeno → 403", c == 403)
    c, _, _ = req("PUT", f"/api/cuentas/{ca['id']}", {"owner_u": "luis"}, headers=HANA)
    check("v1.2.0 PUT no-admin cambiando owner → 403", c == 403)
    c, _, _ = req("DELETE", f"/api/cuentas/{cluis['id']}", headers=HANA)
    check("v1.2.0 DELETE de registro ajeno → 403", c == 403)
    # Import CSV con owner
    c, imp_ok, _ = req("POST", "/api/cuentas/import", raw=b"nombre\nImp Ana\n", headers={**HANA, "Content-Type": "text/csv"})
    check("v1.2.0 import CSV auto-asigna owner (inserted=1)", c == 201 and imp_ok["inserted"] == 1, str((c, imp_ok)))
    c, imp_q, _ = req("GET", "/api/cuentas?search=Imp", headers=HANA)
    check("v1.2.0 registro importado tiene owner_u=ana", c == 200 and imp_q["total"] == 1 and imp_q["data"][0]["owner_u"] == "ana", str(imp_q))
    if imp_q["data"]:
        c, _, _ = req("DELETE", f"/api/cuentas/{imp_q['data'][0]['id']}", headers=HANA)
        check("v1.2.0 borrar cuenta importada propia → 204", c == 204)
    c, imp_bad, _ = req("POST", "/api/cuentas/import", raw=b"nombre,owner_u\nImp Mal,luis\n", headers={**HANA, "Content-Type": "text/csv"})
    check("v1.2.0 import CSV con owner ajeno → 403", c == 403, str((c, imp_bad)))
    # Ruta anidada con own en padre y en hijo
    c, _, _ = req("GET", f"/api/cuentas/{cluis['id']}/lineas", headers=HANA)
    check("v1.2.0 ruta anidada sobre padre ajeno → 403", c == 403)
    c, l1, _ = req("POST", "/api/lineas", {"cuenta": ca["id"], "desc": "Linea 1", "importe": 40}, headers=HANA)
    check("v1.2.0 crear linea 1 (owner required auto-asignado)", c == 201 and l1["owner_u"] == "ana", str(l1))
    # Linea creada por gerente dentro de cuenta de ana (owner distinto) -> ana no debe verla en ruta anidada
    c, l_ger, _ = req("POST", "/api/lineas", {"cuenta": ca["id"], "desc": "Linea Ger", "importe": 10}, headers=HGER)
    check("v1.2.0 gerente crea linea en cuenta de ana", c == 201 and l_ger["owner_u"] == "ger", str(l_ger))
    c, nest_a, _ = req("GET", f"/api/cuentas/{ca['id']}/lineas", headers=HANA)
    check("v1.2.0 ruta anidada filtra hijos propios", c == 200 and nest_a["total"] == 1 and nest_a["data"][0]["id"] == l1["id"], str(nest_a))
    # max_count (2 activas por cuenta) y max_sum (100 por cuenta)
    c, mc_err, _ = req("POST", "/api/lineas", {"cuenta": ca["id"], "desc": "Linea 3", "importe": 10}, headers=HANA)
    check("v1.2.0 max_count bloquea 3ra linea activa con 422", c == 422 and "Máximo 2 lineas activas" in mc_err["error"]["details"][0]["message"], str((c, mc_err)))
    # Cancelar linea de gerente libera cupo (ignoring estado cancelado)
    c, _, _ = req("PUT", f"/api/lineas/{l_ger['id']}", {"estado": "cancelado"}, headers=HGER)
    check("v1.2.0 cancelar linea libera cupo", c == 200)
    c, ms_err, _ = req("POST", "/api/lineas", {"cuenta": ca["id"], "desc": "Linea Cara", "importe": 70}, headers=HANA)
    check("v1.2.0 max_sum bloquea superar 100 con 422", c == 422 and "Máximo 100" in ms_err["error"]["details"][0]["message"], str((c, ms_err)))
    # Import CSV respeta max_count de forma atómica (rollback si una fila rompe)
    c, imp_mc, _ = req("POST", "/api/lineas/import", raw=f"cuenta,desc,importe\n{ca['id']},Ok1,10\n{ca['id']},Sobrepasa,10\n".encode(), headers={**HANA, "Content-Type": "text/csv"})
    check("v1.2.0 import CSV respeta max_count atómicamente (422)", c == 422 and "Máximo 2" in imp_mc["error"]["details"][0]["message"], str((c, imp_mc)))
    c, lineas_after, _ = req("GET", f"/api/cuentas/{ca['id']}/lineas", headers=HGER)
    check("v1.2.0 import CSV fallido no dejó filas parciales", c == 200 and lineas_after["total"] == 2, str(lineas_after))
    # child_count / child_sum + flow require guards
    c, ca_upd, _ = req("GET", f"/api/cuentas/{ca['id']}", headers=HANA)
    check("v1.2.0 child_count y child_sum actualizados en Cuenta", c == 200 and ca_upd["n_lineas"] == 2 and ca_upd["total_lineas"] == 50, str(ca_upd))
    c, guard_err, _ = req("PUT", f"/api/cuentas/{cluis['id']}", {"estado": "cerrada"}, headers=HLUIS)
    check("v1.2.0 on cerrada require bloquea sin lineas con 422", c == 422 and "Agrega al menos una linea" in guard_err["error"]["details"][0]["message"], str((c, guard_err)))
    c, ca_cerr, _ = req("PUT", f"/api/cuentas/{ca['id']}", {"estado": "cerrada"}, headers=HANA)
    check("v1.2.0 on cerrada require permite cerrar cuando total_lineas > 0", c == 200 and ca_cerr["estado"] == "cerrada", str(ca_cerr))
    c, ga2, _ = req("PUT", f"/api/cuentas/{ca['id']}", {"estado": "archivada"}, headers=HANA)
    check("v1.2.0 on cerrada -> archivada require bloquea sin motivo con 422", c == 422 and "Motivo requerido" in ga2["error"]["details"][0]["message"], str((c, ga2)))
    c, ca_arch, _ = req("PUT", f"/api/cuentas/{ca['id']}", {"estado": "archivada", "motivo": "Fin de año"}, headers=HANA)
    check("v1.2.0 on cerrada -> archivada permite con motivo", c == 200 and ca_arch["estado"] == "archivada", str(ca_arch))
    # OpenAPI y client.ts
    c, oapi, _ = req("GET", "/openapi.json")
    in_props = oapi["components"]["schemas"]["LineaInput"]
    check("v1.2.0 OpenAPI marca owner required como opcional y (own) en x-roles", c == 200 and "owner_u" not in in_props.get("required", []) and any("(own)" in r for r in oapi["paths"]["/api/cuentas"]["get"].get("x-roles", [])), str((in_props, oapi["paths"]["/api/cuentas"]["get"])))
    c, tsc, _ = req("GET", "/client.ts")
    check("v1.2.0 client.ts expone ownerField/ownOnly en Me y owner opcional en Input", c == 200 and "ownerField?: string | null" in tsc and "ownOnly?: string[]" in tsc and "owner_u?: string | null;" in tsc and "owner_u?: string;" in tsc)
    # Limpieza v1.2.0
    proc12.terminate(); proc12.wait(3)

    # =================== v1.3.0: packaging, build_site e install.sh offline ===================
    print("-- v1.3.0: manifiestos Homebrew/winget, sitio estático e install.sh")
    v13dir = tempfile.mkdtemp()
    # 1. scripts/gen_packaging.py
    pkg_out = os.path.join(v13dir, "pkg")
    sha_l = "a" * 64
    sha_m = "b" * 64
    sha_w = "c" * 64
    dpx_ver = re.search(r'DPX_VERSION\s+"([^"]+)"', open(os.path.join(ROOT, "src", "version.hpp"), encoding="utf-8").read()).group(1)
    rg = subprocess.run([sys.executable, os.path.join(ROOT, "scripts", "gen_packaging.py"),
                         "--version", dpx_ver, "--sha-linux", sha_l, "--sha-macos", sha_m, "--sha-windows", sha_w,
                         "--out-dir", pkg_out], capture_output=True, text=True)
    rb_p = os.path.join(pkg_out, "homebrew", "detoprox.rb")
    wg_v = os.path.join(pkg_out, "winget", "JuniorValera.Detoprox.yaml")
    wg_i = os.path.join(pkg_out, "winget", "JuniorValera.Detoprox.installer.yaml")
    wg_es = os.path.join(pkg_out, "winget", "JuniorValera.Detoprox.locale.es-ES.yaml")
    wg_en = os.path.join(pkg_out, "winget", "JuniorValera.Detoprox.locale.en-US.yaml")
    check("v1.3.0 gen_packaging.py crea fórmula Homebrew y 4 YAML winget",
          rg.returncode == 0 and all(os.path.exists(x) for x in (rb_p, wg_v, wg_i, wg_es, wg_en)), rg.stdout + rg.stderr)
    rb_txt = open(rb_p, encoding="utf-8").read()
    wgi_txt = open(wg_i, encoding="utf-8").read()
    check("v1.3.0 fórmula Homebrew contiene URLs y SHA-256",
          f'version "{dpx_ver}"' in rb_txt and sha_l in rb_txt and sha_m in rb_txt, rb_txt)
    check("v1.3.0 manifiesto winget 1.6.0 usa zip portable y SHA-256 en mayúsculas",
          "ManifestVersion: 1.6.0" in wgi_txt and "InstallerType: zip" in wgi_txt and
          "NestedInstallerType: portable" in wgi_txt and "PortableCommandAlias: dpx" in wgi_txt and
          f"InstallerSha256: {sha_w.upper()}" in wgi_txt, wgi_txt)
    # 2. scripts/build_site.py (--allow-missing-wasm para CI sin Emscripten)
    site_out = os.path.join(v13dir, "site")
    rs = subprocess.run([sys.executable, os.path.join(ROOT, "scripts", "build_site.py"),
                         "--out", site_out, "--allow-missing-wasm"], capture_output=True, text=True)
    needed = (".nojekyll", "index.html", "install.sh", "install.ps1",
              os.path.join("playground", "index.html"), os.path.join("docs", "LANGUAGE.html"),
              os.path.join("docs", "README.html"))
    check("v1.3.0 build_site.py genera estructura completa",
          rs.returncode == 0 and all(os.path.exists(os.path.join(site_out, p)) for p in needed), rs.stdout + rs.stderr)
    lang_html = open(os.path.join(site_out, "docs", "LANGUAGE.html"), encoding="utf-8").read()
    readme_html = open(os.path.join(site_out, "docs", "README.html"), encoding="utf-8").read()
    check("v1.3.0 docs incluyen botón Abrir en Playground en bloques .dpx",
          "Abrir en Playground" in lang_html or "Abrir en Playground" in readme_html)
    # 3. packaging/install.sh offline (POSIX: Linux y macOS)
    if os.name != "nt":
        import hashlib, platform, tarfile
        os_tag = "macOS" if platform.system() == "Darwin" else "Linux"
        mach = platform.machine().lower()
        arch_tag = "arm64" if mach in ("arm64", "aarch64") else "x86_64"
        repo_dir = os.path.join(v13dir, "mirror")
        pkg_name = f"dpx-v{dpx_ver}-{os_tag}-{arch_tag}"
        stage_dir = os.path.join(v13dir, pkg_name)
        os.makedirs(repo_dir, exist_ok=True)
        os.makedirs(stage_dir, exist_ok=True)
        shutil.copy2(DPX, os.path.join(stage_dir, "dpx"))
        tgz = os.path.join(repo_dir, pkg_name + ".tar.gz")
        with tarfile.open(tgz, "w:gz") as tf:
            tf.add(stage_dir, arcname=pkg_name)
        digest = hashlib.sha256(open(tgz, "rb").read()).hexdigest()
        sha_path = tgz + ".sha256"
        open(sha_path, "w", encoding="utf-8").write(f"{digest}  {pkg_name}.tar.gz\n")
        inst_dest = os.path.join(v13dir, "bin")
        env_i = dict(os.environ, DPX_VERSION=dpx_ver, DPX_INSTALL_DIR=inst_dest,
                     DPX_RELEASE_BASE_URL="file://" + repo_dir)
        ri_ok = subprocess.run(["sh", os.path.join(ROOT, "packaging", "install.sh")],
                               env=env_i, capture_output=True, text=True)
        check("v1.3.0 install.sh offline instala con SHA-256 válido",
              ri_ok.returncode == 0 and os.path.exists(os.path.join(inst_dest, "dpx")) and f"dpx {dpx_ver}" in ri_ok.stdout,
              ri_ok.stdout + ri_ok.stderr)
        # Hash alterado -> debe fallar con código != 0
        open(sha_path, "w", encoding="utf-8").write("0" * 64 + f"  {pkg_name}.tar.gz\n")
        inst_dest2 = os.path.join(v13dir, "bin2")
        env_bad = dict(env_i, DPX_INSTALL_DIR=inst_dest2)
        ri_bad = subprocess.run(["sh", os.path.join(ROOT, "packaging", "install.sh")],
                                env=env_bad, capture_output=True, text=True)
        check("v1.3.0 install.sh rechaza SHA-256 alterado (código != 0)",
              ri_bad.returncode != 0 and not os.path.exists(os.path.join(inst_dest2, "dpx")),
              ri_bad.stdout + ri_bad.stderr)

    # =================== v1.3.1: mejoras UX panel web, guía IA y resumen multimétrica ===================
    print("-- v1.3.1: panel web (refLabel/búsqueda/multimétrica/polling) y guía IA")
    # 1. Guía para IA actualizada a 1.3 con advertencias empíricas
    guide131 = open(os.path.join(ROOT, "docs", "PARA_IA.md"), encoding="utf-8").read()
    check("v1.3.1 PARA_IA.md actualizado a Detoprox 1.3 con advertencias default/flow/child_sum",
          "Detoprox 1.3" in guide131 and "default today()" in guide131 and
          "child_sum(Linea, importe)" in guide131 and "bloques `flow`" not in guide131 and
          "bloque `flow`" in guide131)
    # 2. Panel web servido por dpx run (GET /) + resumen multimétrica real
    v131dpx = os.path.join(v13dir, "mm.dpx")
    open(v131dpx, "w", encoding="utf-8").write('''app MultiMetrica
db "mm.db"
model Factura {
  estado: enum("abierta", "pagada") default "abierta"
  total:  decimal required min(0)
  saldo:  decimal required min(0)
}
''')
    p131, b131, _ = start(v131dpx)
    try:
        with urllib.request.urlopen(b131 + "/", timeout=5) as rp:
            st_ui, ui_html = rp.status, rp.read().decode("utf-8")
        check("v1.3.1 panel web incluye refLabel, búsqueda dinámica ref, resumen multimétrica y polling inteligente",
              st_ui == 200 and "refLabel" in ui_html and "ensureVisibleRefs" in ui_html and
              "refbox" in ui_html and "mchips" in ui_html and "visibilityState==='hidden'" in ui_html and
              "pollStatus" in ui_html and "fetch('/_status'" in ui_html)
        def r131(method, path, body=None):
            data = json.dumps(body).encode() if body is not None else None
            rq = urllib.request.Request(b131 + path, data=data, method=method,
                                        headers={"Content-Type": "application/json"} if data else {})
            with urllib.request.urlopen(rq, timeout=5) as rp:
                return rp.status, json.loads(rp.read().decode())
        r131("POST", "/api/facturas", {"estado": "abierta", "total": 1000, "saldo": 400})
        r131("POST", "/api/facturas", {"estado": "abierta", "total": 500, "saldo": 500})
        r131("POST", "/api/facturas", {"estado": "pagada", "total": 800, "saldo": 0})
        st_mm, mm = r131("GET", "/api/facturas/summary?group=estado&sum=total,saldo&order=-sum_total")
        check("v1.3.1 /summary multimétrica devuelve sum_total y sum_saldo planos con filas y totales",
              st_mm == 200 and mm["group"] == "estado" and mm["total"]["count"] == 3 and
              mm["total"]["sum_total"] == 2300 and mm["total"]["sum_saldo"] == 900 and
              mm["rows"][0]["estado"] == "abierta" and mm["rows"][0]["sum_total"] == 1500 and
              mm["rows"][0]["sum_saldo"] == 900, str(mm))
    finally:
        p131.terminate()
        try: p131.wait(3)
        except Exception: p131.kill()

    for d_ in (ldir, mdir, sdir, stdir, cdir, bdir, pdir, v11dir, v12dir, v12bdir, v13dir, v10dir): shutil.rmtree(d_, ignore_errors=True)
    for d_ in (hdir, d2, d3): shutil.rmtree(d_, ignore_errors=True)
    for d_ in (rdir, adir, fdir): shutil.rmtree(d_, ignore_errors=True)
    shutil.rmtree(tdir, ignore_errors=True)
finally:
    for _p in extra: _p.terminate()
    proc.terminate()
    for _p in [*extra, proc]:
        try: _p.wait(3)
        except Exception: _p.kill()
    shutil.rmtree(tmp, ignore_errors=True)

print(f"\n{passed} OK, {failed} fallos")
sys.exit(1 if failed else 0)
