# Arquitectura

Todo el código es C++17 *header-only* más un `main.cpp`; solo depende de SQLite.

```
 archivo .dpx
      │  src/dtp.hpp        lexer + parser + validador  →  AST (App / Model / Field)
      ▼
 ┌─────────────── AST ───────────────┐
 │                                   │
 gen.hpp                         service.hpp ── db.hpp (SQLite, consultas parametrizadas)
 · OpenAPI 3.0                   · rutas /api/*          ▲
 · cliente TypeScript            · validación           │
 · esquema para la UI            · recarga en vivo      │
 web.hpp (panel + docs)                 ▲
                                        │
                              http.hpp (servidor HTTP/1.1 con hilos)
```

| Archivo | Responsabilidad |
|---|---|
| `src/dtp.hpp` | Lenguaje: tokens, gramática, errores con posición, sugerencias («¿quisiste decir…?») |
| `src/sha256.hpp` | SHA-256, HMAC-SHA256 y PBKDF2 sin dependencias (contraseñas, tokens y sesiones guardados solo como hash) |
| `src/rand.hpp` | Aleatoriedad criptográfica desde `/dev/urandom` (tokens, sesiones, sales) |
| `src/prompt.hpp` | GENERADO desde `docs/PARA_IA.md` (`dpx prompt`) |
| `src/expr.hpp` | Expresiones: AST, comprobación de tipos y evaluador con lógica de tres valores (`check` y campos calculados) |
| `src/json.hpp` | JSON completo (UTF-8, `\uXXXX`, límite de profundidad) |
| `src/db.hpp` | Migración aditiva y CRUD genérico; usuarios (`_dpx_users`); reglas entre registros (`no_overlap` se comprueba **dentro del mismo cerrojo** que el guardado: es atómica); una conexión serializada con mutex |
| `src/templates.hpp` | Plantillas de `dpx new`, GENERADO desde `examples/*.dpx` |
| `editors/vscode/` | Extensión de VS Code (no reimplementa el parser: delega en `dpx check - --json`) |
| `src/http.hpp` | Sockets POSIX, límites, timeouts, cierre ordenado |
| `src/service.hpp` | Enrutado, validación del cuerpo, errores uniformes, recarga atómica |
| `src/gen.hpp` | Generadores desde el AST |
| `src/web.hpp` | HTML/JS embebido del panel y de `/docs` (sin dependencias externas) |
| `src/main.cpp` | CLI |

## Decisiones

- **El AST es la única fuente de verdad.** API, base de datos, OpenAPI, cliente TS y UI se derivan de él, así que no pueden desincronizarse.
- **SQL siempre parametrizado.** Los valores nunca se concatenan; los identificadores provienen del parser (solo `[A-Za-z_][A-Za-z0-9_]*`) y `order` se valida contra la lista de campos.
- **Recarga atómica.** Un `.dpx` inválido nunca reemplaza al válido: se informa el error y se sigue sirviendo.
- **Una conexión SQLite con mutex.** Simple y correcta para prototipado; ver el [ROADMAP](ROADMAP.md) para escalar.

## Relación con «Hexa-Use»

La visión original propone Dominio / Casos de uso / Adaptadores / Config. En esta versión la correspondencia es: **dominio** = AST (`dtp.hpp`), **aplicación** = `service.hpp`, **adaptadores** = `http.hpp` y `db.hpp`. Todavía no hay puertos abstractos ni adaptadores de IA o hardware; eso está en el ROADMAP.

## Cómo añadir algo

- **Un tipo nuevo:** `Type` en `dtp.hpp` → `parseType` y `parseDefault` → mapeos en `db.hpp` (`sqlType`, `row`), `gen.hpp` (`fieldSchemaJson`, `tsType`) y validación en `service.hpp` (`validate`, `toParam`) → UI en `web.hpp` → `docs/GRAMMAR.md` → pruebas.
- **Una anotación:** `parseField` en `dtp.hpp` → validación en `service.hpp` → OpenAPI en `gen.hpp`.
- **Una plantilla:** crea `examples/<nombre>.dpx` y ejecuta `make templates`.
