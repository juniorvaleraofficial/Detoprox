# Cambios

## 1.3.1 — guía para IA, paridad WASM `/summary` y mejoras del panel web

### Mejorado
- **Guía para IA (`docs/PARA_IA.md` y `dpx prompt`):** actualizada a **Detoprox 1.3** con advertencias explícitas contra `default today()`/`default now()` (solo literales constantes), requisito de bloque `flow` para usar `enter <estado>` en `access`, patrón corregido de facturación (`importe` guardado y validado con `check` para `child_sum(Linea, importe)` en lugar de sumar solo `precio`) y recomendación de orden de campos `text` para etiquetas de `ref`.
- **Paridad del simulador WebAssembly (`wasm/` y Playground):** `/api/<ruta>/summary` devuelve ahora el mismo contrato JSON plano que el servidor nativo (`sum_<campo>`, `avg_<campo>`, `min_<campo>`, `max_<campo>`, clave de grupo con el nombre del campo, `rows = [total]` sin `group`, validación de `order` y tope de 10 métricas / límite 1000). El Playground añade etiquetas `ref` enriquecidas y resumen multimétrica.
- **Panel web (`src/web.hpp`):**
  - Etiquetas `ref` más descriptivas combinando `#id` con hasta **2 campos `text`** (excluyendo `owner`).
  - Selectores `ref` escalables con búsqueda dinámica al servidor (`search=`) cuando el catálogo supera 15 registros o las 200 opciones precargadas, más carga puntual de registros referenciados fuera de página en tabla y formulario de edición.
  - **Resumen multimétrica:** selección simultánea mediante chips (`Registros`, `Suma`, `Promedio`) en una sola tabla con fila de totales y ordenación/barra proporcional al hacer clic en los encabezados.
  - **Sondeo inteligente de `/_status`:** pausa automática cuando la pestaña está oculta, mientras se pide inicio de sesión o antes de cargar el esquema, usando `fetch` directo para evitar diálogos `401` duplicados.

### Corregido
- `tests/e2e.py` lee ahora `DPX_VERSION` dinámicamente desde `src/version.hpp` en las pruebas de `gen_packaging.py` e `install.sh`.

## 1.3.0 — Playground WebAssembly, sitio de documentación e instaladores

### Añadido
- **Módulo WebAssembly (`wasm/`):** el compilador, formateador, generadores (esquema, OpenAPI, TypeScript) y un simulador completo en memoria (`owner`/`own`, `flow` con `set` y `require`, `max_count`/`max_sum`, `child_count`/`child_sum`, `on_delete`, filtros y resúmenes sobre calculados) compilados a WebAssembly con Emscripten `4.0.4` (`make wasm`, probado con `node wasm/test_wasm.js`).
- **Sitio estático de documentación + Playground (`site/`, `scripts/build_site.py`, `.github/workflows/pages.yml`):** portada en español, documentación HTML con buscador, tabla de contenidos, botón Copiar y «Abrir en Playground ↗» en bloques `.dpx`, y Playground interactivo sin dependencias externas en GitHub Pages.
- **Instaladores de 1 comando (`packaging/install.sh`, `packaging/install.ps1`):** descarga verificada por SHA-256 para Linux, macOS y Windows (incluyendo DLLs UCRT64 y actualización de `PATH`), con opción `--with-vscode` / `-WithVSCode`.
- **Manifiestos Homebrew y winget (`scripts/gen_packaging.py`, `packaging/`):** generación automática de `detoprox.rb` y los 4 YAML de winget (schema `1.6.0`), adjuntos en cada Release mediante el nuevo job `build-manifests` de `release.yml`.
- **Portabilidad:** soporte `#if defined(__EMSCRIPTEN__)` en `src/platform.hpp`; versión `1.3.0` en `src/version.hpp` y extensión de VS Code `1.3.0`.

## 1.2.0 — permisos por registro, condiciones en flujos y reglas agregadas

### Añadido
- **Permisos por registro (`owner` y `own`):** anotación `owner` para campos `text` (autoasignación al usuario actual; solo `admin` puede reasignarlo) y modificador `own` en `access` (`read own`, `update own`, `delete own`), aplicado en listado, obtención, actualización, borrado, `summary`, CSV, rutas anidadas y panel web (`/_me` expone `ownerField` y `ownOnly`).
- **Condiciones en flujos (`require`):** soporte de `on <estado> require <expr> [message "..."]` y `on <desde> -> <destino> require <expr> [message "..."]` (requiere booleano verdadero; `false` o `null` devuelven `422`).
- **Reglas agregadas atómicas (`max_count` y `max_sum`):** límites por grupo (`per`) con exclusión opcional (`ignoring`), validados bajo el cerrojo de base de datos en `POST`, `PUT` e importación CSV.
- **Agregados entre modelos (`child_count` y `child_sum`):** nuevas funciones para campos calculados, reglas `check` y condiciones `require`, con validación semántica multimodelo diferida y creación automática de índices `ix_<tabla>_<ref>` en columnas `ref`.
- **Herramientas:** `dpx fmt`, `schemaJson`, OpenAPI (`x-roles` y `owner` opcional en `Input`), cliente TypeScript (`Me`), Studio, servidor LSP y extensión de VS Code `1.2.0` actualizados.

## 1.1.0 — campos calculados en resúmenes, filtros y ordenación

### Añadido
- **Campos calculados consultables:** ahora se puede filtrar (`?total=540`, `?total_gte=100`, `?vip=true`), ordenar (`?order=-total`) y agrupar o agregar en resúmenes (`GET /api/<ruta>/summary?group=vip&sum=total&avg=subtotal&min=total&max=total`) sobre campos calculados, respetando la misma semántica de `NULL` y desempate (`id ASC`) que SQLite. La ruta rápida en SQL se mantiene sin sobrecoste cuando la consulta no usa calculados.
- **Panel web y OpenAPI:** el panel permite ordenar por columnas calculadas (`ƒ`), filtrar por ellas en la barra de Filtros y seleccionarlas en el diálogo **Resumen**. OpenAPI documenta los filtros de campos calculados.
- **Versión centralizada (`src/version.hpp`):** CLI, servicio y servidor LSP comparten `DPX_VERSION`.

### Cambiado
- **CI/Release:** acciones actualizadas a versiones con Node 24 (`actions/checkout@v7`, `actions/upload-artifact@v7`, `actions/setup-node@v7`, `softprops/action-gh-release@v3`), eliminando los avisos de Node 20 obsoleto; `push` en CI se limita a `main` para evitar ejecuciones duplicadas en ramas con PR abierto.
- **Windows:** la compilación pasa de MSYS2 MINGW64 (en desuso) a **UCRT64**, con detección automática vía `ldd` de todas las DLLs necesarias de `/ucrt64/bin/`.
- **Documentación:** `docs/VISION_VS_ESTADO.md`, `docs/ESTADO.md`, `docs/API.md`, `docs/LANGUAGE.md`, `docs/PARA_IA.md` y `docs/ROADMAP.md` actualizados al estado 1.1.0.

## 1.0.0 — listo para producción

Tema: seguridad operacional, auditoría persistente, SDK TypeScript completo y plantillas empresariales reales.

### Añadido
- **Auditoría persistente (`_dpx_audit`):** registra `login`, `login_failed`, `logout`, `password_change`, `create`, `update`, `transition`, `delete` e `import` (nunca contraseñas ni tokens). Consultable vía `GET /api/_audit` (solo `admin` cuando hay auth), CLI `dpx audit` y modal **Auditoría** en el panel.
- **Límite de intentos compatible con proxy (`--trust-proxy` / `DPX_TRUST_PROXY=1`):** usa el primer valor de `X-Forwarded-For` o `X-Real-IP` únicamente cuando se habilita; sin el flag ignora esas cabeceras para evitar suplantación.
- **Caducidad de tokens de API (`--expires-days N`):** en `dpx users add` y `dpx users token`; `dpx users list` añade la columna `CADUCA` (`nunca`, fecha o `EXPIRADO`).
- **Cambio de contraseña de autoservicio (`POST /_password`):** verifica la contraseña actual en tiempo constante, cierra sesiones anteriores, devuelve una sesión nueva y añade el botón **Contraseña** al panel.
- **Esquema privado y CORS configurable:** `--private-schema` (`DPX_PRIVATE_SCHEMA=1`) protege `/_schema`, `/openapi.json` y `/client.ts`; `--cors <origen>` (`DPX_CORS`) restringe CORS y añade `Vary: Origin`.
- **SDK TypeScript completo:** añade `login()`, `logout()`, `changePassword()`, `audit()` y `listRelated()`, verificado con Node 22 (`--experimental-strip-types`) junto a `clients/typescript/hooks.ts`.
- **Plantillas empresariales reales:** `examples/clinica.dpx` y `examples/facturacion.dpx`.

## 0.12.0 — Detoprox Studio, LSP, formateador e IA integrada

### Añadido
- **Detoprox Studio (`dpx studio` / `dpx run --studio`):** IDE web en `/studio` con editor de código y diagnósticos en vivo con corrección rápida, diseñador visual de modelos/relaciones/flujos/permisos, asistente IA y vista previa en vivo (`App`, `Docs`, `OpenAPI`, `Cliente TS`). Protegido con cabecera CSRF `X-DPX-Studio: 1` y rol `admin` cuando hay auth.
- **Servidor de lenguaje (`dpx lsp`):** JSON-RPC 2.0 sobre stdio con diagnósticos, autocompletado, hover, ir a definición y formateo.
- **Formateador canónico (`dpx fmt [--write|--check]`):** preserva comentarios iniciales y valida round-trip con `dpx::parse`.
- **Asistente IA (`dpx ask "<desc>" [-o out.dpx] [--from base.dpx]`):** compatible con APIs OpenAI Chat Completions (`DPX_AI_KEY`, `DPX_AI_URL`, `DPX_AI_MODEL`), con hasta 3 reintentos autocorrectivos guiados por el error exacto del parser.
- **Extensión de VS Code `1.0.0`:** comando `detoprox.studio`, soporte de `on_delete`, funciones `v0.11` y snippet `refcascade`.

## 0.11.0 — relaciones, rutas anidadas, Windows nativo y despliegue

### Añadido
- **Portabilidad Windows nativa (`src/platform.hpp`, `src/rand.hpp`):** Winsock, `BCryptGenRandom`, `gmtime_s`/`localtime_s`, consola sin eco, enlace en `CMakeLists.txt` y matriz de CI/Release para Linux, macOS y Windows (MSYS2 MinGW64).
- **Políticas `on_delete restrict | cascade | set_null`** en campos `ref`, aplicadas transaccionalmente en SQLite con protección ante ciclos y rollback atómico.
- **Rutas anidadas:** `GET /api/<padre>/<id>/<hijo>[?via=<campo>]`, con metadatos `children` en `/_schema` y documentación OpenAPI.
- **Nuevas funciones de expresión:** `now()`, `days_between(a, b)`, `coalesce(a, b)` (evaluación perezosa), `trim(s)` y `endswith(s, sufijo)`.
- **Panel web:** barra de **Filtros** por campo (compartida con Resumen y CSV), botones de navegación a registros relacionados, prellenado en `+ Nuevo`, vista imprimible (`Imprimir` + `@media print`) y aviso de recarga corregido a `.dpx`.
- **Despliegue:** `Dockerfile` multi-etapa no-root, `.dockerignore`, `deploy/docker-compose.yml`, `deploy/Caddyfile`, `deploy/nginx.conf`, `deploy/detoprox.service` y `docs/DEPLOY.md`.
- **HTTP:** textos de estado reales para `401 Unauthorized`, `403 Forbidden` y `429 Too Many Requests`, y cabeceras `X-Frame-Options: SAMEORIGIN` y `Referrer-Policy: same-origin`.

## 0.10.0 — uso real

Tema: lo que hace falta para que alguien que **no programa** pueda usarlo a diario.

### Añadido
- **Inicio de sesión con usuario y contraseña** en el panel (`dpx users passwd <nombre> <archivo.dpx>`, mínimo 10 caracteres, se pide sin mostrarla). Contraseñas guardadas con **PBKDF2-HMAC-SHA256 (120 000 iteraciones, sal propia)**. `POST /_login` devuelve una **sesión que caduca** (12 h, `--session-hours`); `POST /_logout` la cierra; cambiar la contraseña o borrar al usuario cierra sus sesiones. Los tokens de API de la 0.9 siguen funcionando.
- **Límite de intentos:** 5 fallos de un usuario o 10 desde una IP bloquean 15 s, 30 s, 60 s… hasta 15 min (`429` + `Retry-After`). Un usuario inexistente responde igual y tarda lo mismo que uno real.
- **Resúmenes:** `GET /api/<ruta>/summary?group=campo[:day|month|year]&sum=…&avg=…&min=…&max=…&order=…&limit=…` con los mismos filtros y búsqueda del listado; recuento por grupo y totales. Botón **Resumen** en el panel con barras. Respeta los permisos de lectura. OpenAPI y cliente TypeScript (`summary()`).
- **Copias de seguridad:** `dpx backup` (copia consistente aunque el servidor esté en marcha, verificada con `integrity_check`; no sobrescribe; `--keep N`; `--check archivo.db`) y automáticas con `dpx run --backup-every H --backup-keep N`.
- **`dpx prompt`** y `docs/PARA_IA.md`: una guía para que ChatGPT, Claude u otra IA escriba el `.dpx` a partir de una descripción. **Cada ejemplo de la guía se valida con el parser en las pruebas.**
- HMAC-SHA256 y PBKDF2 propios, verificados con los vectores de RFC 4231 y contra la implementación de referencia de Python.

### Cambiado
- Panel: el cuadro de acceso pide **usuario y contraseña** (con enlace para usar un token de API). `Salir` cierra también la sesión en el servidor.
- `users list` muestra quién tiene contraseña. La CI comprueba también `src/prompt.hpp`.

### Corregido durante la verificación
- `min`/`max` de un campo de **fecha** en un resumen devolvía el año como número (`2026`) en vez de la fecha.

### Compatibilidad
- Las bases de datos de la 0.9 se migran solas (se añaden las columnas de contraseña y la tabla de sesiones; los usuarios y tokens existentes siguen valiendo). Sin cambios en el lenguaje `.dpx`: los archivos de la 0.9 funcionan igual.

## 0.9.0 — usuarios, roles y reglas entre registros

### Añadido
- **Usuarios y roles:** `roles recepcion, gerente` (más `admin`, que existe siempre) y, por modelo, `access { read any  create recepcion  update …  delete …  enter cancelada gerente }`. `any` = cualquier usuario con sesión; lo no listado es solo para admin; con roles declarados, un modelo sin `access` también.
- **`enter <estado> roles`:** quién puede pasar a un estado de un `flow` (los permisos de transición por rol que faltaban en la 0.8).
- **`dpx users add|list|token|remove`:** cada usuario con su propio token (256 bits, se muestra una sola vez). En la base de datos solo se guarda el **hash SHA-256**. La revocación y la renovación valen al instante, sin reiniciar. SHA-256 propio, verificado con los vectores oficiales.
- **Cerrado por defecto:** un archivo que declara permisos y no tiene usuarios ni token rechaza todo (`401`) y `dpx run` lo avisa. El token maestro `DPX_TOKEN` de la 0.7 sigue funcionando y equivale a `admin`.
- **`403 forbidden`** con el mensaje de quién sí puede; **`GET /_me`** (quién eres y qué puedes hacer); el panel muestra tu sesión (`ana · recepcion`) con **Salir** y **oculta lo que tu rol no puede hacer** (Nuevo, Importar, Editar, Borrar y las transiciones prohibidas).
- **`unique (a, b, …)`**: unicidad compuesta; el `409` nombra los campos.
- **`no_overlap inicio, fin [per campos] [ignoring campo valores] [message "…"]`**: rangos que no pueden solaparse (semiabiertos: salida y entrada el mismo día no chocan). Se comprueba **dentro del mismo cerrojo que el guardado**, así que es atómico: 24 peticiones simultáneas por el mismo hueco dejan entrar exactamente una. Rige también en `PUT` y en la importación CSV (error con el número de fila).
- OpenAPI: `x-roles` en cada operación. Cliente TypeScript: `me()` y la interfaz `Me`. `/_schema` expone `roles` y `access`.
- Plantilla `hotel` (roles, permisos por estado, sin solapes, unicidad compuesta). Errores del parser con línea, columna y sugerencia para todo lo nuevo.
- **Extensión de VS Code 0.4.0:** autocompletado dentro de `access` (acciones, roles declarados, estados de `enter`), de `no_overlap` (campos de rango, `per`, `ignoring` y sus valores) y `unique (`; ayuda y resaltado de las palabras nuevas; fragmentos.

### Compatibilidad
- Los archivos y las bases de datos de la 0.8 funcionan sin cambios: sin `roles`, `access` ni usuarios, el comportamiento es el de siempre (abierto, o protegido solo por `DPX_TOKEN`). `access`, `roles`, `no_overlap`, `ignoring`, `per` y `enter` solo son palabras especiales en su posición; `unique: text` o un campo llamado `access` siguen siendo válidos. Los nombres de modelo que empiecen por `_dpx` quedan reservados.
- Se añade la tabla `_dpx_users` a la base de datos de la app (solo contiene hashes de tokens).

## 0.8.0 — flujos de estado y acciones

### Añadido
- **`flow`**: `flow estado { nuevo -> pagado, cancelado  pagado -> enviado }` limita las transiciones de un campo `enum`. El estado inicial es el `default`; los estados sin salida son finales. Aplica a `POST`, `PUT` y a la importación CSV.
- **Acciones `on <estado> set <campo> = <expresión>`**: se ejecutan al entrar en un estado (p. ej. `on pagado set pagado_en = today()`), con tipos comprobados al leer el archivo; prevalecen sobre un valor enviado a mano y pasan por la validación normal. Las reglas `check` se evalúan después.
- Errores del parser para flujos con línea, columna y sugerencia (estado inexistente, campo que no es `enum`, sin `default`, transición a sí mismo, acción de tipo incorrecto…).
- **Panel:** etiqueta de estado, **botones de transición** en cada fila (solo los destinos válidos) y formulario de edición restringido al estado actual y sus destinos.
- `/_schema`, OpenAPI y cliente TypeScript describen el flujo (`PedidoFlows`, comentarios en el campo).
- Plantilla `pedidos` (flujo de cinco estados con acciones) y `->` en la gramática.
- **Extensión de VS Code 0.3.0:** autocompletado dentro de `flow` (estados del enum, campos a asignar, expresiones), ayuda para `flow`/`on`/`set`, resaltado de la flecha y fragmentos.

### Corregido
- El encabezado del cliente TypeScript y la descripción de OpenAPI aún mencionaban `.dtp`.
- La plantilla `inventario` mencionaba `.dtp` en su comentario.

### Compatibilidad
- Sin cambios incompatibles: los modelos sin `flow` se comportan igual. `flow` y `on` solo son palabras reservadas dentro de un bloque `flow`; un campo llamado `flow` sigue siendo válido.

## 0.7.0 — reglas, campos calculados y acceso con token

### Añadido
- **Expresiones en el lenguaje**, comprobadas por tipos al leer el archivo (los errores traen línea, columna y sugerencia): operadores `+ - * / %`, comparaciones `== != < <= > >=`, lógicos `and or not`, paréntesis, textos, números, `true`/`false`/`null` y funciones `len`, `lower`, `upper`, `contains`, `startswith`, `abs`, `round`, `min`, `max`, `if` y `today`.
- **Reglas `check`** en un campo (`fin: date check fin > inicio message "…"`) o en el modelo (en una línea nueva). Se evalúan al crear y al actualizar (en un `PUT`, sobre el registro completo ya mezclado); todas las reglas incumplidas se informan juntas con `422`. Un campo vacío no hace fallar una regla.
- **Campos calculados** `total: decimal = precio * cantidad`: no se guardan, se calculan al responder (JSON, listados y CSV), solo pueden usar campos declarados antes, no se pueden enviar, ordenar ni filtrar, y la importación CSV ignora sus columnas.
- **Acceso con token** (`dpx run --token T` o variable `DPX_TOKEN`, mínimo 16 caracteres): la API (`/api/*`) exige `Authorization: Bearer <token>` (comparación en tiempo constante, respuesta `401` con `WWW-Authenticate`). El panel pide el token; el cliente TypeScript acepta `{ token }`; OpenAPI declara el esquema Bearer (opcional). **`dpx token`** genera uno aleatorio de 256 bits.
- **Extensión de VS Code 0.2.0:** autocompletado (tipos, anotaciones, modelos para `ref`, campos y funciones dentro de expresiones, valores de `enum`), ayuda al pasar el cursor, resaltado de reglas, operadores y funciones, fragmentos nuevos y el comando «Vista previa del panel».
- Plantilla y ejemplo **`reservas`** (reglas y campos calculados). `dpx check` muestra las reglas y los calculados.
- Errores de expresión durante la recarga en vivo indican el modelo y la posición, y la versión anterior sigue sirviendo.
- `/_status` informa `auth` (si hay token).

### Corregido durante la verificación
- `upper()` y `lower()` dejaban sin cambiar las letras acentuadas (`ANA PéREZ`); ahora cubren ASCII y Latin-1 (á, é, í, ó, ú, ñ, ü, ç…).
- El panel, con un token incorrecto, no volvía a pedirlo y conservaba el inválido; ahora lo descarta, avisa «Token incorrecto» y lo pide de nuevo (hasta 3 intentos).

### Compatibilidad
- Sin cambios incompatibles en archivos válidos de la 0.6, con una excepción menor: `and`, `or`, `not`, `true`, `false` y `null` pasan a ser **palabras reservadas** y ya no pueden usarse como nombre de campo.
- `-` es ahora un operador para el lexer (los valores negativos de `min(-3)` y `default -1` siguen funcionando).
- Una base de datos de la 0.6 se abre sin cambios (los campos calculados no crean columnas).

## 0.6.0 — datos reales y herramientas de autor

### Cambio de extensión (decisión de producto)
- **`.dpx` es la extensión oficial** (coincide con el comando `dpx` y con la visión del proyecto). Los `.dtp` de la 0.5 **siguen funcionando** con un aviso de desuso; se retirará el alias en una versión futura anunciada aquí. Las plantillas y ejemplos pasan a `.dpx`.

### Añadido
- **Tipos nuevos:** `date`, `datetime`, `enum("a","b")` y **relaciones** `ref Modelo` (claves foráneas reales; autorreferencias y referencias hacia adelante).
- **Validación de referencias** con error por campo (`422`) y protección al borrar (`409 in_use`).
- **Filtros por rango** `campo_gte` / `campo_lte` para `int`, `decimal`, `date` y `datetime`.
- **CSV:** exportación (`?format=csv`, UTF-8 con BOM, neutraliza fórmulas de hojas de cálculo) e importación transaccional `POST /api/<ruta>/import` (todo o nada, errores por fila). Botones en el panel.
- **Panel:** selectores para `enum` y `ref` (con nombres), campos de fecha nativos.
- **`dpx check --json`** (diagnósticos legibles por máquina) y **`dpx check - --json --name archivo.dpx`** (lee texto sin guardar por stdin).
- **Extensión de VS Code** (`editors/vscode`): resaltado, fragmentos y errores en vivo.
- **Plantilla `tienda`** (clientes, productos y pedidos) que usa relaciones, `enum` y fechas.
- **Gramática formal** en EBNF (`docs/GRAMMAR.md`).
- **Comunidad:** `CONTRIBUTING`, `CODE_OF_CONDUCT`, `SECURITY`, plantillas de issues y de Pull Request.
- **Releases:** workflow que compila y adjunta binarios a cada etiqueta `v*` (sin probar hasta la primera etiqueta).
- Cliente TypeScript: tipos literales para `enum`, `csvUrl()` e `importCsv()`.
- OpenAPI: filtros por rango, `format`, esquema `enum`/`date`/`date-time` y ruta de importación.

### Corregido
- Las posiciones de error cuentan **caracteres**, no bytes (importante con tildes y para los editores).
- La CLI acepta las opciones antes o después del archivo (`dpx check --json app.dpx` y `dpx check app.dpx --json`, `dpx ts -o c.ts app.dpx`); antes fallaba con un mensaje confuso.

### Compatibilidad
- Sin cambios incompatibles en la API ni en archivos `.dpx` válidos de la 0.5.1. Una base de datos creada con 0.5.x se abre y migra sin pérdida.

## 0.5.1

### Corregido
- Rutas con plural en español: `Proveedor` ahora genera `/api/proveedores` (antes `/api/proveedors`), `Ciudad` → `/api/ciudades`, `Luz` → `/api/luces`.
  **Cambio de comportamiento:** modelos cuyo nombre termina en consonante cambian de ruta respecto a 0.5.0 (la tabla en SQLite se llama como la ruta, así que una base creada con 0.5.0 para ese modelo quedaría sin usar).

## 0.5.0

**Primera versión que ejecuta lo que documenta.**

### Añadido
- Lenguaje `.dtp`: lexer, parser y validador con errores `archivo:línea:columna` y sugerencias.
- Servidor HTTP con hilos, límites de tamaño y de tiempo, y cierre ordenado.
- CRUD REST generado desde el modelo, con paginación, búsqueda, orden, filtros y validación (`422` por campo, `409` en `unique`).
- Capa SQLite con consultas parametrizadas y migración aditiva.
- Panel web y documentación interactiva generados (`/`, `/docs`).
- OpenAPI 3.0 y cliente TypeScript generados desde el AST (`/openapi.json`, `/client.ts`).
- Recarga en vivo del `.dtp` (una versión inválida no tumba la app).
- CLI: `run`, `check`, `new`, `openapi`, `ts`. Plantillas: inventario, tareas, contactos.
- `Makefile`, `CMakeLists.txt`, CI (Linux y macOS), pruebas unitarias y de extremo a extremo.

### Corregido / reemplazado
- La CLI `dpx` no compilaba (includes apuntaban a rutas inexistentes).
- `dpx serve` ya no es un servidor de demostración sin API.
- El workflow de CI nunca se ejecutaba (no existía `CMakeLists.txt`).
- `json_parse_min.h` (búsqueda por `strstr`, vulnerable a confusión de claves) se sustituyó por un parser JSON real.
- El runtime HTTP leía una sola vez con buffers fijos; ahora lee el cuerpo completo y aplica límites.

### Eliminado
- `lang/`, `compiler/`, `tools/`, `src/adapters`, `src/core`, `src/config`, `api/`, `cmake/`, `tests/*/.gitkeep`: estructura vacía o duplicada. El historial de git conserva lo anterior.
- `docs/07-10-2025.md` (describía capacidades inexistentes); sustituido por `docs/ESTADO.md`.
- `BUILD.md` (la raíz solo contenía un mensaje de commit); la guía de compilación está en el README y en `docs/QUICKSTART.md`.

### Movido
- `lang/tools/react/hooks.ts` → `clients/typescript/hooks.ts`.
