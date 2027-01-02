# Hoja de ruta de Detoprox

## Hitos completados

| Versión | Tema | Estado |
|---|---|---|
| **0.5.x – 0.8** | Núcleo CRUD, relaciones `ref`, `date`/`datetime`/`enum`, CSV, expresiones, `check`, calculados, flujos `flow` | ✅ |
| **0.9** | Usuarios con rol, `access` (`read`, `create`, `update`, `delete`, `enter`), `unique(...)`, `no_overlap` atómico | ✅ |
| **0.10** | Inicio de sesión PBKDF2, sesiones con caducidad, límite de intentos, resúmenes, copias de seguridad, `dpx prompt` | ✅ |
| **0.11** | Windows nativo (`platform.hpp`), `on_delete` transaccional, rutas anidadas, `now`/`days_between`/`coalesce`/`trim`/`endswith`, filtros/impresión en panel, Docker/Caddy/Nginx/systemd y CI de 3 SO | ✅ |
| **0.12** | Detoprox Studio (`dpx studio`), servidor LSP (`dpx lsp`), formateador (`dpx fmt`), `dpx ask` autocorrectivo, extensión VS Code `1.0.0` | ✅ |
| **1.0.0** | Auditoría persistente (`_dpx_audit` / `dpx audit`), `--trust-proxy`, expiración de tokens (`--expires-days`), cambio de contraseña (`POST /_password`), `--private-schema`, `--cors`, SDK TypeScript + hooks React verificados, plantillas `clinica` y `facturacion` | ✅ |
| **1.1.0** | Campos calculados en resúmenes (`/summary`), filtros (`_gte`/`_lte`), ordenación y panel web; CI en Node 24 y Windows MSYS2 UCRT64 con detección automática de DLLs | ✅ |
| **1.2.0** | Permisos por registro (`owner` / `own`), condiciones en flujos (`on ... require`), reglas agregadas (`max_count`, `max_sum`) y funciones entre modelos (`child_count`, `child_sum`), índices automáticos en `ref` | ✅ |
| **1.3.0** | Módulo WebAssembly con simulador en memoria (`wasm/`), sitio estático de docs + Playground en GitHub Pages (`site/`, `scripts/build_site.py`, `pages.yml`), instaladores de 1 comando (`install.sh`, `install.ps1`) y manifiestos Homebrew/winget (`scripts/gen_packaging.py`) | ✅ |

## Siguientes pasos (1.x)

- Exportación nativa a PDF desde plantillas de reporte e integraciones de avisos (correo / webhooks).
- PostgreSQL / réplicas opcionales para cargas de alta concurrencia.
- Publicación de la extensión VS Code en Marketplace y Open VSX, y envío de manifiestos a `homebrew-core` y `winget-pkgs`.
- Verificación continua de uso real con equipos externos y estabilidad semántica `1.x`.
