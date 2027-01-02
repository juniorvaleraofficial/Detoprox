# Estado actual — Detoprox 1.3.0

## Qué está implementado y verificado

- **Núcleo del lenguaje `.dpx` (`src/dtp.hpp`, `src/expr.hpp`):** modelos, tipos (`text`, `int`, `decimal`, `bool`, `date`, `datetime`, `enum`, `ref`), `on_delete restrict | cascade | set_null`, `owner` (propiedad por registro), reglas `check`, campos calculados, flujos `flow` con acciones `on <estado> set` y condiciones `on [desde ->] <estado> require`, `roles` y `access` (`read`, `create`, `update`, `delete`, `own`, `enter`), `unique(a, b)`, `no_overlap` atómico, reglas agregadas atómicas (`max_count`, `max_sum`), funciones `len`, `lower`, `upper`, `trim`, `contains`, `startswith`, `endswith`, `abs`, `round`, `min`, `max`, `if`, `coalesce`, `today`, `now`, `days_between`, `child_count`, `child_sum`.
- **API REST y SQLite (`src/db.hpp`, `src/service.hpp`):** CRUD, búsqueda, filtros por campo e intervalos (`_gte`/`_lte`), ordenación y resúmenes (`/summary`) **sobre campos guardados y calculados**, auto-índices `ix_<ruta>_<campo>` en columnas `ref`, rutas anidadas (`/api/<padre>/<id>/<hijo>[?via=<campo>]`), `on_delete` transaccional, `own` en todas las operaciones, CSV import/export transaccional, recarga atómica en vivo.
- **Seguridad y operación:** contraseñas PBKDF2-HMAC-SHA256 (120 000 iteraciones), sesiones con caducidad (`--session-hours`), tokens de API con caducidad opcional (`--expires-days`), cambio de contraseña de autoservicio (`POST /_password`), límite de intentos con `--trust-proxy`, auditoría persistente (`_dpx_audit`, `GET /api/_audit`, `dpx audit`), `--private-schema`, `--cors`, copias de seguridad en caliente (`dpx backup`).
- **Herramientas y distribución:** Playground WebAssembly y sitio estático de documentación en GitHub Pages (`wasm/`, `site/`, `scripts/build_site.py`), instaladores de 1 comando (`install.sh` / `install.ps1` con verificación SHA-256), generador de manifiestos Homebrew y winget (`scripts/gen_packaging.py`, `packaging/`), Detoprox Studio (`dpx studio`), servidor LSP (`dpx lsp`), formateador canónico (`dpx fmt`), generador IA con autocorrección (`dpx ask`), guía offline (`dpx prompt`), extensión de VS Code `1.3.0`, cliente TypeScript completo + hooks de React, y 9 plantillas (`contactos`, `tareas`, `inventario`, `tienda`, `pedidos`, `reservas`, `hotel`, `clinica`, `facturacion`).
- **Portabilidad y despliegue:** capa `src/platform.hpp` (Linux, macOS, Windows nativo y WebAssembly/Emscripten), `Dockerfile`, `deploy/docker-compose.yml`, `deploy/Caddyfile`, `deploy/nginx.conf`, `deploy/detoprox.service`, `docs/DEPLOY.md`, y workflows de CI/Release/Pages (acciones Node 24; Windows MSYS2 UCRT64 con copia automática de DLLs vía `ldd`).

## Suite de verificación

- Pruebas unitarias C++ (`build/test_core`) con AddressSanitizer y UBSan.
- Pruebas E2E Python (`tests/e2e.py`) cubriendo CRUD, seguridad, calculados en consultas/resúmenes, `owner`/`own`, `require`, `max_count`/`max_sum`, `child_count`/`child_sum`, `on_delete`, rutas anidadas, `fmt`, `lsp`, `studio`, `ask`, `audit`, `gen_packaging.py`, `build_site.py`, `install.sh` offline y Node 22 (`client.ts` + `hooks.ts`).
- Pruebas WASM en Node 22 (`wasm/test_wasm.js`).
- Pruebas de la extensión de VS Code (`editors/vscode/test/test.js`).
- Compilación con `make`, `make wasm` y `CMake`.

## Notas honestas sobre alcance

- La compilación en macOS y Windows nativo, así como el despliegue de GitHub Pages, se validan a través de GitHub Actions (`ci.yml`, `release.yml`, `pages.yml`), ya que el entorno local de desarrollo es Linux.
- El TLS/HTTPS se delega a un proxy inverso (Caddy/Nginx); ver [DEPLOY.md](DEPLOY.md).
- La extensión de VS Code `1.3.0` está verificada a nivel de lógica, gramática e integración con `dpx check - --json`; se publica como `detoprox-<versión>.vsix` (con su `.sha256`) en cada Release de GitHub; la publicación en Marketplace queda para la fase 1.4.
- Los manifiestos de Homebrew y winget se generan y validan automáticamente en cada Release; su envío a los repositorios públicos (`homebrew-core` / `microsoft/winget-pkgs`) queda pendiente de publicación externa.
