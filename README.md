# Detoprox 1.0

**Donde las ideas se convierten en sistemas.**

Detoprox es una herramienta *spec-to-system* escrita en C++17 (con SQLite embebido y cero dependencias externas de runtime) que convierte un archivo declarativo `.dpx` en:

- **API REST completa** (`/api/*`) con CRUD, paginación, búsqueda, filtros por campo, rutas anidadas (`/api/clientes/1/facturas`), resúmenes (`/summary`) y CSV import/export transaccional.
- **Base de datos SQLite** con migración aditiva automática, WAL, `unique(a, b)`, `no_overlap` atómico y políticas `on_delete restrict | cascade | set_null` transaccionales.
- **Panel web** (`/`) con filtros por campo, navegación de relaciones, botones de transición de estados, resumen con barras, vista imprimible (`@media print`), cambio de contraseña y auditoría.
- **Detoprox Studio** (`/studio`) — IDE web integrado con editor de código, diagnósticos en vivo con corrección rápida, diseñador visual de modelos, asistente IA y vista previa en tiempo real.
- **Documentación OpenAPI 3.0** (`/openapi.json` y `/docs`) y **cliente TypeScript** (`/client.ts` + hooks de React en `clients/typescript/hooks.ts`).
- **Herramientas de desarrollo**: servidor LSP nativo (`dpx lsp`), formateador canónico (`dpx fmt`), generador con IA (`dpx ask`), guía offline (`dpx prompt`) y extensión de VS Code `1.0.0`.
- **Seguridad y operación**: contraseñas PBKDF2-HMAC-SHA256 (120 000 iteraciones), sesiones con caducidad, tokens de API con caducidad opcional (`--expires-days`), límite de intentos compatible con proxy (`--trust-proxy`), auditoría persistente (`_dpx_audit` / `dpx audit`), esquema privado opcional (`--private-schema`), CORS configurable (`--cors`) y copias de seguridad en caliente (`dpx backup`).

## Inicio rápido

### Compilar (Linux / macOS)

```bash
make          # compila build/dpx (solo requiere g++/clang++ C++17 y libsqlite3-dev)
make test     # pruebas unitarias, E2E, Node 22 SDK TS y extensión de VS Code
sudo make install
```

### Compilar (Windows nativo con MSYS2 UCRT64)

```bash
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sqlite3
g++ -std=c++17 -O2 -Wall -Wextra -pthread src/main.cpp -o build/dpx.exe -lsqlite3 -lws2_32 -lbcrypt -static-libgcc -static-libstdc++
```

### Tu primera app en 30 segundos

```bash
dpx new facturacion mi_negocio.dpx
dpx studio mi_negocio.dpx
```

Abre `http://localhost:3000/studio` (o `http://localhost:3000/` para el panel de operación).

Plantillas incluidas en `examples/` (disponibles con `dpx new <nombre>`): `contactos`, `tareas`, `inventario`, `tienda`, `pedidos`, `reservas`, `hotel`, `clinica`, `facturacion`.

## Ejemplo `.dpx`

```dpx
app Facturacion
db "facturacion.db"
roles ventas, contabilidad, gerencia

model Cliente {
  nombre:   text required minlen(2)
  rnc:      text unique
  etiqueta: text = trim(coalesce(rnc, "Consumidor final"))
  access {
    read   any
    create ventas, gerencia
    update ventas, gerencia
    delete gerencia
  }
}

model Factura {
  cliente:    ref Cliente required on_delete restrict
  numero:     text required unique
  emitida:    date required
  vence:      date required check vence >= emitida message "el vencimiento debe ser posterior a la emisión"
  plazo_dias: int = days_between(emitida, vence)
  subtotal:   decimal required min(0)
  total:      decimal = round(subtotal * 1.18, 2)
  estado:     enum("borrador", "emitida", "pagada", "anulada") default "borrador"
  pagada_en:  date

  flow estado {
    borrador -> emitida, anulada
    emitida  -> pagada, anulada
    on pagada set pagada_en = today()
  }
}
```

## Comandos principales

| Comando | Uso |
|---|---|
| `dpx run <archivo.dpx>` | API REST + panel web + docs (recarga en vivo) |
| `dpx studio <archivo.dpx>` | Igual que `run`, habilitando Detoprox Studio en `/studio` |
| `dpx check <archivo.dpx> [--json]` | Valida sintaxis, tipos, referencias, flujos y permisos |
| `dpx fmt <archivo.dpx> [--write\|--check]` | Formateo canónico con verificación round-trip |
| `dpx lsp` | Servidor de lenguaje (LSP) por stdio JSON-RPC 2.0 |
| `dpx ask "<desc>" [-o out.dpx]` | Genera y autovalida `.dpx` con API OpenAI-compatible |
| `dpx prompt` | Imprime la guía completa para usar con cualquier IA sin conexión |
| `dpx users add\|passwd\|list\|token\|remove` | Gestión de usuarios, roles, contraseñas y expiración de tokens |
| `dpx audit <archivo.dpx>` | Consulta el registro persistente de auditoría |
| `dpx backup <archivo.dpx>` | Copias consistentes en caliente + `--check` |
| `dpx openapi` / `dpx ts` | Exporta `openapi.json` o `client.ts` |
| `dpx new <plantilla> [archivo]` | Crea una app a partir de las 9 plantillas |

## Despliegue en producción

Consulta [docs/DEPLOY.md](docs/DEPLOY.md) para desplegar con **Docker Compose + Caddy (HTTPS automático)**, **Nginx**, **systemd** o **Windows nativo**.

## Documentación

- [Guía rápida](docs/QUICKSTART.md)
- [Lenguaje `.dpx`](docs/LANGUAGE.md) y [gramática EBNF](docs/GRAMMAR.md)
- [Referencia de la API REST](docs/API.md)
- [Arquitectura](docs/ARCHITECTURE.md)
- [Despliegue en producción](docs/DEPLOY.md)
- [Guía para IA](docs/PARA_IA.md)
- [Seguridad](SECURITY.md)
- [Extensión de VS Code y Studio](docs/VSCODE_Y_STUDIO.md)
- [Estado actual](docs/ESTADO.md) y [hoja de ruta](docs/ROADMAP.md)
- [Registro de cambios](CHANGELOG.md)

## Licencia

MIT — ver [LICENSE](LICENSE).
