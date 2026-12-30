# Detoprox para VS Code

Soporte para archivos `.dpx` de [Detoprox](https://github.com/juniorvaleraofficial/Detoprox):

- **Resaltado de sintaxis** (modelos, campos, tipos, anotaciones, `on_delete`, cadenas, números y funciones de `1.0`).
- **Errores en vivo** mientras escribes, con línea, columna y la sugerencia «¿quisiste decir…?». Usa el texto sin guardar.
- **Permisos y reglas entre registros:** dentro de `access` completa acciones, roles declarados en `roles` y estados de `enter`; en `no_overlap` los campos de rango, `per`, `ignoring` y sus valores; en `unique (` los campos. Ayuda y resaltado para `roles`, `access`, `no_overlap`, `per`, `ignoring`, `enter`, `any` y `on_delete` (`restrict`, `cascade`, `set_null`).
- **Flujos de estado y funciones `1.0`:** dentro de `flow` completa los estados del enum (con comillas si tienen espacios), los campos que `on … set` puede asignar y sus expresiones; resalta `flow`, `on`, `set`, `->` y las funciones (`now`, `days_between`, `coalesce`, `trim`, `endswith`, etc.).
- **Autocompletado** según el contexto: tipos tras `:`, anotaciones, modos de `on_delete` en campos `ref`, nombres de modelo tras `ref`, valores de un `enum` en `default`, y campos y funciones dentro de `check` y de campos calculados.
- **Ayuda al pasar el cursor** sobre tipos, anotaciones, funciones y campos.
- **Servidor LSP (`dpx lsp`):** el binario incluye además un servidor stdio JSON-RPC 2.0 compatible con otros editores (diagnósticos, completado, hover, ir a definición y formateo).
- **Vista previa** del panel junto al editor (*Detoprox: Vista previa del panel*).
- **Fragmentos** (`app`, `model`, `text`, `int`, `decimal`, `bool`, `date`, `datetime`, `enum`, `ref`, `refcascade`).
- Comandos: **Detoprox: Ejecutar este archivo (`dpx run`)**, **Detoprox: Abrir Detoprox Studio (`dpx studio`)**, **Detoprox: Abrir el panel en el navegador** y **Detoprox: Vista previa del panel (junto al editor)**.

## Requisitos

El ejecutable `dpx` (descárgalo de [Releases](https://github.com/juniorvaleraofficial/Detoprox/releases) o compílalo con `make` en la raíz del repo y añádelo al `PATH`, o indica la ruta en el ajuste `detoprox.path`).

## Probarla sin publicar

1. Descarga `detoprox-1.2.0.vsix` desde **Releases** y ejecuta `code --install-extension detoprox-1.2.0.vsix`.
2. O abre la carpeta `editors/vscode` en VS Code y pulsa **F5** (se abre una ventana de desarrollo) y abre `examples/facturacion.dpx`.

También puedes copiar esta carpeta a `~/.vscode/extensions/detoprox-1.2.0` (en Windows: `%USERPROFILE%\.vscode\extensions\detoprox-1.2.0`) y reiniciar VS Code.

Para empaquetarla localmente: `npx --yes @vscode/vsce package --skip-license`.

## Ajustes

| Ajuste | Por defecto | Qué hace |
|---|---|---|
| `detoprox.path` | `dpx` | ruta del ejecutable |
| `detoprox.port` | `3000` | puerto del comando «Ejecutar» |
| `detoprox.checkOnType` | `true` | validar al escribir (si no, al abrir y guardar) |

## Estado

Versión **1.2.0**. La gramática, la configuración, los fragmentos, el autocompletado, el hover y la lógica de diagnósticos están probados automáticamente con `node editors/vscode/test/test.js <ruta-a-dpx>` (**40 comprobaciones OK**). Si encuentras cualquier detalle dentro de VS Code, abre un issue.
