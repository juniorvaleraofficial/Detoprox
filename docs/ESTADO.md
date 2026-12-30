# Estado actual — Detoprox 1.0.0

## Qué está implementado y verificado

- **Núcleo del lenguaje `.dpx` (`src/dtp.hpp`, `src/expr.hpp`):** modelos, tipos (`text`, `int`, `decimal`, `bool`, `date`, `datetime`, `enum`, `ref`), `on_delete restrict | cascade | set_null`, reglas `check`, campos calculados, flujos `flow` con acciones `on <estado> set`, `roles` y `access` (`read`, `create`, `update`, `delete`, `enter`), `unique(a, b)`, `no_overlap` atómico, funciones `len`, `lower`, `upper`, `trim`, `contains`, `startswith`, `endswith`, `abs`, `round`, `min`, `max`, `if`, `coalesce`, `today`, `now`, `days_between`.
- **API REST y SQLite (`src/db.hpp`, `src/service.hpp`):** CRUD, búsqueda, filtros por campo e intervalos (`_gte`/`_lte`), rutas anidadas (`/api/<padre>/<id>/<hijo>[?via=<campo>]`), `on_delete` transaccional con protección ante ciclos, resúmenes (`/summary`), CSV import/export transaccional, recarga atómica en vivo.
- **Seguridad y operación:** contraseñas PBKDF2-HMAC-SHA256 (120 000 iteraciones), sesiones con caducidad (`--session-hours`), tokens de API con caducidad opcional (`--expires-days`), cambio de contraseña de autoservicio (`POST /_password`), límite de intentos con `--trust-proxy`, auditoría persistente (`_dpx_audit`, `GET /api/_audit`, `dpx audit`), `--private-schema`, `--cors`, copias de seguridad en caliente (`dpx backup`).
- **Herramientas y experiencia de desarrollo:** Detoprox Studio (`dpx studio`), servidor LSP (`dpx lsp`), formateador canónico (`dpx fmt`), generador IA con autocorrección (`dpx ask`), guía offline (`dpx prompt`), extensión de VS Code `1.0.0`, cliente TypeScript completo + hooks de React, y 9 plantillas (`contactos`, `tareas`, `inventario`, `tienda`, `pedidos`, `reservas`, `hotel`, `clinica`, `facturacion`).
- **Portabilidad y despliegue:** capa `src/platform.hpp` (Linux, macOS y Windows nativo con Winsock/`BCryptGenRandom`), `Dockerfile`, `deploy/docker-compose.yml`, `deploy/Caddyfile`, `deploy/nginx.conf`, `deploy/detoprox.service`, `docs/DEPLOY.md`, y workflows de CI/Release para los tres sistemas operativos (acciones en Node 24; Windows con MSYS2 UCRT64).

## Suite de verificación

- Pruebas unitarias C++ (`build/test_core`) con AddressSanitizer y UBSan.
- Pruebas E2E Python (`tests/e2e.py`) cubriendo CRUD, seguridad, flujos, `on_delete`, rutas anidadas, `fmt`, `lsp`, `studio`, `ask` (mock LLM), `audit`, `trust-proxy`, expiración de tokens, `/_password`, `private-schema`, `cors` y ejecución real en Node 22 de `client.ts` + `clients/typescript/hooks.ts`.
- Pruebas de la extensión de VS Code (`editors/vscode/test/test.js`).
- Compilación con `make` y `CMake`.

## Notas honestas sobre alcance

- La compilación en macOS y Windows nativo se valida a través de GitHub Actions CI (`ubuntu-latest`, `macos-latest`, `windows-latest`), ya que el entorno local de desarrollo es Linux.
- El TLS/HTTPS se delega a un proxy inverso (Caddy/Nginx); ver [DEPLOY.md](DEPLOY.md).
- La extensión de VS Code `1.0.0` está verificada a nivel de lógica, gramática e integración con `dpx check - --json`; se publica como `detoprox-<versión>.vsix` (con su `.sha256`) en cada Release de GitHub; la publicación en Marketplace queda para la fase 1.4.
