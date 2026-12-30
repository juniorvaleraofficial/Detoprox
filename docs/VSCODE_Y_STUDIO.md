# Extensión de VS Code y Detoprox Studio

## Extensión de VS Code (`1.0.0`)

Ubicada en `editors/vscode/`:

- **Resaltado TextMate** completo (`model`, `ref`, `on_delete`, `flow`, `on ... set`, `roles`, `access`, `unique`, `no_overlap`, `check`, todas las funciones de `1.0`).
- **Errores en vivo** delegando en `dpx check - --json` (sin reimplementar el parser).
- **Autocompletado y ayuda** (tipos, modelos tras `ref`, modos de `on_delete`, anotaciones, roles, estados de `flow`, campos y funciones).
- **Fragmentos (snippets)** para apps, modelos, tipos, reglas, flujos, permisos y relaciones `refcascade`.
- **Comandos:**
  - `Detoprox: Ejecutar este archivo (dpx run)`
  - `Detoprox: Abrir Detoprox Studio (dpx studio)`
  - `Detoprox: Abrir el panel en el navegador`
  - `Detoprox: Vista previa del panel (junto al editor)`

Para empaquetar localmente:

```bash
cd editors/vscode
npx --yes @vscode/vsce package --skip-license
code --install-extension detoprox-1.0.0.vsix
```

## Servidor de lenguaje LSP (`dpx lsp`)

Detoprox incluye un servidor LSP sin dependencias sobre stdio JSON-RPC 2.0 (`dpx lsp`) con:

- Diagnósticos instantáneos al abrir, editar y guardar (`textDocument/publishDiagnostics`).
- Autocompletado (`textDocument/completion`).
- Ayuda contextual Markdown (`textDocument/hover`).
- Ir a definición para modelos y campos (`textDocument/definition`).
- Formateo canónico (`textDocument/formatting`).

## Detoprox Studio (`dpx studio`)

IDE web integrado servido por el propio binario en `http://localhost:3000/studio` (deshabilitado en `dpx run` salvo que se pase `--studio`):

1. **Código `.dpx`:** editor con numeración de líneas, indentación con `Tab`, diagnósticos en vivo con corrección rápida en un clic, `Formatear` (`/_studio/fmt`) y `Guardar y aplicar` (`Ctrl+S` → `/_studio/save` con recarga en vivo).
2. **Diseñador visual:** tarjetas de modelos, campos, relaciones (`ref` + `on_delete`), flujos y permisos, más asistentes interactivos para crear modelos y añadir campos.
3. **Asistente IA:** prepara el prompt completo para cualquier chat o llama directamente a `POST /_studio/ask` cuando `DPX_AI_KEY` está configurado.
4. **Vista previa en vivo:** pestañas para `App viva` (`/`), `API docs` (`/docs`), `OpenAPI` (`/openapi.json`) y `Cliente TS` (`/client.ts`), con actualización automática al cambiar la versión del esquema.

Seguridad: todas las rutas `/_studio/*` exigen la cabecera `X-DPX-Studio: 1` (bloqueo CSRF) y, cuando hay autenticación activa, `/_studio/source`, `/_studio/save` y `/_studio/ask` exigen rol `admin`.
