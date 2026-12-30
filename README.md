<p align="center"><img src="assets/detoprox-readme-hero.svg" alt="Detoprox" width="640"></p>

<h3 align="center">Describe tus datos en un archivo. Obtén una app completa funcionando.</h3>

<p align="center"><em>Where ideas become systems · Donde las ideas se convierten en sistemas</em></p>

---

**Detoprox** convierte una descripción corta (`.dpx`) en un sistema que ya corre: **API REST, base de datos SQLite, panel web, documentación interactiva y cliente TypeScript**, todo generado por un solo binario (solo necesita SQLite).

```
inventario.dpx  ──►  dpx run  ──►  API REST + panel web + /docs + client.ts
```

> **Extensión `.dpx`**: es la oficial desde la 0.6. Los archivos `.dtp` de la 0.5 se siguen aceptando (con un aviso); renómbralos a `.dpx`.

## En 30 segundos

```bash
make                                   # compila (necesita g++ y libsqlite3-dev)
./build/dpx new inventario mi_app.dpx  # crea un ejemplo
./build/dpx run mi_app.dpx --open      # ¡listo!
```

Abre <http://localhost:3000>: tabla con búsqueda, orden y paginación, formularios con validación, y documentación de la API en `/docs`.

Tu archivo `.dpx` es esto:

```
app Inventario

model Producto {
  nombre: text required minlen(2) maxlen(80)
  sku:    text unique
  precio: decimal required min(0)
  stock:  int default 0 min(0)
  activo: bool default true
}
```

## Qué obtienes

| | |
|---|---|
| **API REST** | `GET/POST /api/productos`, `GET/PUT/DELETE /api/productos/{id}` con paginación, búsqueda, orden y filtros (igualdad y rangos) |
| **Relaciones** | `cliente: ref Cliente` con claves foráneas reales; el panel muestra un selector con nombres |
| **Validación** | tipos (`int`, `text`, `decimal`, `bool`, `date`, `datetime`, `enum`, `ref`), `required`, `unique`, rangos y longitudes; errores `422` con el detalle por campo |
| **Flujos de estado** | `flow estado { nuevo -> pagado, cancelado }`: solo se permiten las transiciones declaradas; acciones `on pagado set pagado_en = today()`; botones de transición en el panel |
| **Reglas y cálculos** | `fin: date check fin > inicio message "…"` y `total: decimal = precio * cantidad`: expresiones comprobadas por tipos al leer el archivo |
| **Usuarios y roles** | `roles recepcion, gerente` + `access { create recepcion … enter cancelada gerente }`; **entran con usuario y contraseña** (sesiones que caducan, límite de intentos) o con un token de API; el panel oculta lo que tu rol no puede hacer |
| **Reglas entre registros** | `no_overlap entrada, salida per habitacion` (sin solapes, atómico) y `unique (a, b)` |
| **CSV** | exporta (`?format=csv`) e importa (`POST /api/…/import`, todo o nada) desde el panel o la API |
| **Resúmenes** | totales y agrupación (`/api/pedidos/summary?group=estado&sum=total`, por día, mes o año) con barras en el panel (botón **Resumen**) |
| **Copias de seguridad** | `dpx backup` (consistente, con el servidor en marcha, verificada) y automáticas con `dpx run --backup-every 24` |
| **Para una IA** | `dpx prompt` imprime una guía para que ChatGPT, Claude u otra escriba tu `.dpx`; sus ejemplos se validan automáticamente |
| **Panel web** | `/` — administra tus datos desde el navegador (modo claro/oscuro) |
| **Docs interactivas** | `/docs` — prueba cada endpoint desde el navegador · `/openapi.json` |
| **Cliente TypeScript** | `/client.ts` — tipado por modelo, listo para React (`clients/typescript/hooks.ts`) |
| **Recarga en vivo** | edita el `.dpx` y todo se actualiza solo; añadir campos migra la base sin perder datos |
| **Errores amables** | `app.dpx:4:12 — tipo desconocido 'txt'. ¿quisiste decir 'text'?` |

## Comandos

```
dpx run <archivo.dpx> [--port N] [--host IP] [--db ruta] [--open] [--token T]
dpx check <archivo.dpx> [--json]        valida y resume (--json para editores)
dpx new <plantilla> [archivo]           inventario · tareas · contactos · tienda · reservas · pedidos · hotel
dpx token                               genera un token aleatorio seguro
dpx users add|list|token|passwd|remove ...  usuarios con rol, su token y su contraseña para el panel
dpx backup <archivo.dpx> [destino.db]   copia de seguridad verificada (también --check, --keep N)
dpx prompt                              guía para que una IA escriba tu .dpx
dpx openapi <archivo.dpx> [-o salida]   openapi.json
dpx ts <archivo.dpx> [-o salida]        cliente TypeScript
```

## Editor

Extensión de VS Code en [`editors/vscode`](editors/vscode): resaltado, fragmentos, **errores en vivo** mientras escribes, **autocompletado** (tipos, anotaciones, modelos para `ref`, campos y funciones dentro de expresiones), ayuda al pasar el cursor (también dentro de `flow`) y vista previa del panel junto al editor.

## Seguridad (léelo antes de exponerlo)

Detoprox v0.10 es una herramienta de **desarrollo y prototipado**. Por defecto escucha solo en `127.0.0.1`. Tiene **usuarios con rol y permisos por modelo**; entran con **usuario y contraseña** (PBKDF2-SHA256 con sal, sesiones que caducan, bloqueo tras intentos fallidos) o con un token de API (guardado solo como hash SHA-256), más un token maestro opcional (`DPX_TOKEN`). Un archivo que declara permisos y no tiene usuarios **rechaza todo**; un archivo **sin** permisos ni usuarios deja la API **abierta** a quien alcance el puerto. Límites honestos: **sin TLS** (HTTP en claro), sin registro de auditoría, sin caducidad de los tokens de API, y el límite de intentos vive en memoria (se reinicia con el servidor): no lo publiques en Internet sin un proxy con HTTPS. El esquema (`/_schema`, `/openapi.json`) es público y revela modelos y permisos. Las consultas SQL son siempre parametrizadas y el servidor impone límites (cuerpo 1 MiB, cabeceras 16 KiB, timeouts, 128 conexiones). Detalle en [SECURITY](SECURITY.md).

## Estado

Funciona hoy: lenguaje con `model`, relaciones, `enum` y fechas, **reglas `check`, campos calculados, flujos de estado con acciones, usuarios y roles con permisos, reglas entre registros (`no_overlap`, `unique(a, b)`)**; CRUD, validación, CSV, **resúmenes, copias de seguridad, inicio de sesión con contraseña**, panel, docs, cliente TS, recarga en vivo y migración aditiva. Verificado con 221 pruebas unitarias, 337 de extremo a extremo (incluye ataques básicos, concurrencia, transacciones, bloqueo por intentos, sesiones que caducan y copias de seguridad), 38 de la extensión de VS Code y sanitizers. Plataformas: Linux y macOS (en Windows, usa WSL: el ejecutable nativo es la siguiente prioridad). Detalle, y lo que **no** se ha podido verificar, en [docs/ESTADO.md](docs/ESTADO.md) y [docs/ROADMAP.md](docs/ROADMAP.md).

## Documentación

- [Guía rápida](docs/QUICKSTART.md) · [Guía para que una IA escriba tu `.dpx`](docs/PARA_IA.md)
- [Referencia del lenguaje `.dpx`](docs/LANGUAGE.md) · [Gramática formal](docs/GRAMMAR.md)
- [Referencia de la API REST](docs/API.md)
- [Arquitectura](docs/ARCHITECTURE.md)
- [Visión vs. estado real](docs/VISION_VS_ESTADO.md) · [Hoja de ruta](docs/ROADMAP.md) · [VS Code y Studio](docs/VSCODE_Y_STUDIO.md) · [Visión a largo plazo](docs/vision/Detoprox_Use_Cases.md) · [Cambios](CHANGELOG.md)

## Contribuir

```bash
make test        # unitarias + extremo a extremo
```

Lee [CONTRIBUTING](CONTRIBUTING.md) y el [código de conducta](CODE_OF_CONDUCT.md). Para vulnerabilidades, [SECURITY](SECURITY.md). Ideas bienvenidas, sobre todo: permisos por registro, límite de intentos y más plantillas. Licencia [MIT](LICENSE).
