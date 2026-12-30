# Arquitectura de Detoprox 1.0

Todo el núcleo es C++17 *header-only* más `src/main.cpp`; la única dependencia externa de compilación y ejecución es SQLite 3 (más `ws2_32` y `bcrypt` del sistema en Windows).

```
 archivo .dpx
      │  src/dtp.hpp         lexer + parser + validador  →  AST (App / Model / Field)
      ▼
 ┌──────────────── AST ────────────────┐
 │                                     │
 gen.hpp / fmt.hpp / lsp.hpp     service.hpp ── db.hpp (SQLite, WAL, transacciones)
 · OpenAPI 3.0                   · /api/* CRUD + rutas anidadas + /summary
 · Cliente TypeScript + auth     · /api/_audit (auditoría persistente)
 · Esquema /_schema (+ children) · /_login, /_logout, /_password, /_me
 · Formateador canónico          · /studio + /_studio/* (CSRF + admin)
 · Servidor LSP (JSON-RPC 2.0)   · Recarga atómica en vivo
                                       ▲
 web.hpp (panel + docs)                │
 studio.hpp (IDE web)            http.hpp (HTTP/1.1 multiplataforma)
                                       │
                                 platform.hpp (POSIX / Winsock / tiempo / getpass)
```

| Archivo | Responsabilidad |
|---|---|
| `src/platform.hpp` | Portabilidad POSIX / Windows: sockets, timeouts, `gmtime`/`localtime`, consola sin eco, apertura de navegador |
| `src/rand.hpp` | Entropía criptográfica (`BCryptGenRandom` en Windows, `/dev/urandom` en POSIX) |
| `src/sha256.hpp` | SHA-256, HMAC-SHA256 y PBKDF2 sin dependencias |
| `src/json.hpp` | Parser y serializador JSON estricto (UTF-8, `\uXXXX`, límite de profundidad) |
| `src/expr.hpp` | AST, comprobación de tipos y evaluador de 3 valores (`now`, `today`, `days_between`, `coalesce`, `trim`, `endswith`, etc.) |
| `src/dtp.hpp` | Lenguaje `.dpx`: `model`, `ref` + `on_delete`, `flow`, `roles`, `access`, `unique(...)`, `no_overlap`, `check`, campos calculados |
| `src/fmt.hpp` | Formateador canónico de `.dpx` con preservación de comentarios iniciales y validación round-trip |
| `src/lsp.hpp` | Servidor LSP sobre stdio JSON-RPC 2.0 (diagnósticos, completado, hover, definición, formateo) |
| `src/ai.hpp` | Cliente OpenAI-compatible con reintentos autocorrectivos guiados por `dpx::parse` (`dpx ask` y Studio IA) |
| `src/db.hpp` | SQLite WAL: migración aditiva, CRUD, resúmenes, `on_delete` transaccional, `no_overlap` atómico, usuarios, sesiones, `_dpx_audit` |
| `src/gen.hpp` | Generadores OpenAPI 3.0, `/_schema` y cliente TypeScript (`DetoproxClient`) |
| `src/http.hpp` | Servidor HTTP/1.1 multiplataforma con hilos, límites, cabeceras de seguridad y CORS |
| `src/web.hpp` | Panel web (`/`) con filtros, relaciones, resúmenes, impresión, auditoría y cambio de contraseña + `/docs` |
| `src/studio.hpp` | Detoprox Studio (`/studio`): editor, diagnósticos en vivo, diseñador visual, IA y vista previa |
| `src/service.hpp` | Enrutado REST/auth/audit/Studio, validación, límite de intentos con `--trust-proxy`, recarga atómica |
| `src/templates.hpp` | GENERADO desde `examples/*.dpx` por `scripts/gen_templates.py` |
| `src/prompt.hpp` | GENERADO desde `docs/PARA_IA.md` por `scripts/gen_templates.py` |
| `src/main.cpp` | CLI (`run`, `studio`, `check`, `fmt`, `lsp`, `ask`, `audit`, `users`, `backup`, `prompt`, `new`, `openapi`, `ts`, `token`) |
