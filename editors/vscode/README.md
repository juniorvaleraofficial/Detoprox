# Detoprox para VS Code

Soporte para archivos `.dpx` de [Detoprox](https://github.com/detoprox/Detoprox):

- **Resaltado de sintaxis** (modelos, campos, tipos, anotaciones, cadenas, números).
- **Errores en vivo** mientras escribes, con línea, columna y la sugerencia «¿quisiste decir…?». Usa el texto sin guardar.
- **Permisos y reglas entre registros:** dentro de `access` completa acciones, roles declarados en `roles` y estados de `enter`; en `no_overlap` los campos de rango, `per`, `ignoring` y sus valores; en `unique (` los campos. Ayuda y resaltado para `roles`, `access`, `no_overlap`, `per`, `ignoring`, `enter` y `any`.
- **Flujos de estado:** dentro de `flow` completa los estados del enum (con comillas si tienen espacios), los campos que `on … set` puede asignar y sus expresiones; resalta `flow`, `on`, `set` y la flecha `->`.
- **Autocompletado** según el contexto: tipos tras `:`, anotaciones, nombres de modelo tras `ref`, valores de un `enum` en `default`, y campos y funciones dentro de `check` y de campos calculados.
- **Ayuda al pasar el cursor** sobre tipos, anotaciones, funciones y campos.
- **Vista previa** del panel junto al editor (*Detoprox: Vista previa del panel*).
- **Fragmentos** (`app`, `model`, `text`, `int`, `decimal`, `bool`, `date`, `datetime`, `enum`, `ref`).
- Comandos: **Detoprox: Ejecutar este archivo** y **Detoprox: Abrir el panel en el navegador**.

## Requisitos

El ejecutable `dpx` (compílalo con `make` en la raíz del repo y añádelo al `PATH`, o indica la ruta en el ajuste `detoprox.path`).

## Probarla sin publicar

1. Abre la carpeta `editors/vscode` en VS Code y pulsa **F5** (se abre una ventana de desarrollo).
2. En esa ventana abre `examples/tienda.dpx`.

O instálala en tu VS Code copiando esta carpeta a `~/.vscode/extensions/detoprox-0.1.0` (en Windows: `%USERPROFILE%\.vscode\extensions\detoprox-0.1.0`) y reiniciando.

Para empaquetarla: `npx @vscode/vsce package`.

## Ajustes

| Ajuste | Por defecto | Qué hace |
|---|---|---|
| `detoprox.path` | `dpx` | ruta del ejecutable |
| `detoprox.port` | `3000` | puerto del comando «Ejecutar» |
| `detoprox.checkOnType` | `true` | validar al escribir (si no, al abrir y guardar) |

## Estado

Versión 0.4.0. La gramática, la configuración, los fragmentos y la lógica de diagnósticos están probados con `node editors/vscode/test/test.js <ruta-a-dpx>`. **No se ha probado dentro de un VS Code real** (no disponible donde se desarrolló): la lógica de autocompletado y ayuda se probó sobre todas las posiciones del cursor de los ejemplos, y los diagnósticos contra un `dpx` real, pero no el comportamiento del editor ni la vista previa (un `iframe` a `localhost` dentro de un *webview*). Si algo falla al abrirla, es un error de la extensión, no de tu archivo; abre un issue.
