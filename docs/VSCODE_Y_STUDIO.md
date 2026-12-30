# Extensión de VS Code y editor propio (Detoprox Studio)

## 1. ¿Cuándo es "suficientemente estable"?
Se publica la extensión cuando se cumplan **todos**:
- Gramática del `.dpx` sin cambios incompatibles durante 2 versiones seguidas.
- `dpx check --json` estable (formato de diagnósticos documentado y probado).
- CI verde en Linux y macOS (y Windows vía WSL/binario).
- Binarios descargables por release.
- Al menos 5 usuarios reales usando el lenguaje.

## 2. Extensión de VS Code — por etapas

**Estado (0.9):** extensión **0.4.0** en `editors/vscode`. Hecho: resaltado (incluidos `flow`, `on`, `set`, `->`, `roles`, `access` y `no_overlap`), fragmentos, **errores en vivo** con el texto sin guardar, **autocompletado y ayuda** (calculados en la propia extensión, sin servidor de lenguaje), comandos de ejecución y **vista previa** del panel (etapas A–D). Probado con `node editors/vscode/test/test.js` (lógica de gramática, autocompletado, ayuda y diagnósticos contra un `dpx` real); **falta probarlo en un VS Code real**, sobre todo la vista previa. Pendiente: servidor de lenguaje completo (E: renombrar, ir a definición) y F.

| Etapa | Qué | Esfuerzo aprox. | Depende de |
|---|---|---|---|
| A | **Resaltado** (gramática TextMate `.tmLanguage.json`), configuración de lenguaje (comentarios `#`/`//`, llaves), *snippets* (`model`, campos comunes) | 1–2 días | nada |
| B | **Diagnósticos** en el editor: ejecuta `dpx check --json` al guardar y subraya con línea/columna y la sugerencia «¿quisiste decir…?» | 3–5 días | `check --json` |
| C | Comandos: **Detoprox: Run / Stop / Open Panel**, terminal integrado, barra de estado con puerto | 3–5 días | binario `dpx` |
| D | **Vista previa en vivo**: *webview* con el panel generado (`/`) junto al editor; se recarga sola al guardar (ya existe `/_status`) | 1 semana | recarga en vivo (hecho) |
| E | **Servidor de lenguaje (LSP):** autocompletado (tipos, anotaciones, nombres de modelos), *hover* (qué hace cada anotación), ir a definición, renombrar | 2–3 semanas | `dpx lsp` (parser en modo servidor) o parser a WebAssembly |
| F | Panel de datos y botón «Generar cliente TS» | 1 semana | — |

Estructura sugerida: carpeta `editors/vscode/` en el mismo repo (`package.json`, `syntaxes/dpx.tmLanguage.json`, `language-configuration.json`, `snippets/`, `src/extension.ts`). Publicar en el Marketplace con `vsce` y en Open VSX. La extensión **no reimplementa** el parser: delega en `dpx` (una sola fuente de verdad).

Prerrequisito de código: añadir `dpx check --json` que emita `[{"file","line","col","message","suggestion"}]` y `dpx lsp` (stdio JSON-RPC) más adelante.

## 3. Editor propio: Detoprox Studio

**Recomendación honesta:** *no* escribir un motor de editor de texto desde cero (cursor, selección, IME, accesibilidad, undo: años de trabajo) ni bifurcar VS Code. Un editor propio solo vale la pena si ofrece **algo que VS Code no tiene**. Detoprox Studio ofrece justo eso: un entorno donde describes el sistema y *lo ves vivo*.

**Qué es:** una app web servida por el propio `dpx` (`dpx studio`), después empaquetable como app de escritorio (Tauri/Electron). Reutiliza lo que ya existe: parser con errores amables, recarga en vivo, panel generado, `/docs`.

Vistas:
1. **Descripción** — editor de texto del `.dpx` (embeber CodeMirror 6 o Monaco; resaltado y diagnósticos gratis con lo ya hecho en la extensión).
2. **Diseñador visual** — modelos como tarjetas; añadir campos, tipos y reglas con clics; edita el `.dpx` por debajo (texto y visual siempre sincronizados).
3. **App viva** — el panel generado, al lado, que se actualiza con cada cambio.
4. **Datos** — explorador de tablas, importar/exportar CSV, datos de ejemplo generados.
5. **Asistente de IA** — «describe lo que necesitas»: propone el `.dpx`, muestra el *diff* y lo valida con el parser antes de aplicarlo.
6. **Publicar** — exportar cliente, imagen Docker, o proyecto listo para desplegar.

Principios de diseño ("para estos tiempos"): resultado visible en segundos, lenguaje natural + estructura (no solo código), la IA propone y **tú apruebas**, todo local por defecto (privacidad), atajos de teclado y paleta de comandos, modo claro/oscuro, español primero con i18n.

Fases: S0 prototipo (editor + app viva, 2–3 sem) → S1 diagnósticos y diseñador visual → S2 asistente de IA → S3 empaquetado de escritorio. Empezar S0 solo tras la extensión etapa D (comparten vista previa).

## 4. Orden recomendado
`check --json` → extensión A–D → LSP (E) → `dpx studio` S0 → IA (`dpx ask`) → diseñador visual → escritorio.
