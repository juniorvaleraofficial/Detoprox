# Estado del proyecto

**Versión:** 0.10.0 · **Fecha:** diciembre de 2026

## Funciona y está probado

- Lenguaje `.dpx` con `app`, `db` y `model`; tipos `int`, `text`, `decimal`, `bool`, `date`, `datetime`, `enum`, `ref`; anotaciones `required`, `unique`, `default`, `min`, `max`, `minlen`, `maxlen`, `check`.
- **Expresiones** comprobadas por tipos al leer el archivo (los errores traen línea, columna y sugerencia): aritmética, comparaciones, `and`/`or`/`not` con lógica de tres valores, y las funciones `len`, `lower`, `upper`, `contains`, `startswith`, `abs`, `round`, `min`, `max`, `if`, `today`.
- **Reglas `check`** (en un campo o en el modelo) evaluadas al crear y actualizar (en `PUT` sobre el registro ya combinado con lo guardado), con mensaje propio; un campo vacío hace que la regla no se aplique, salvo que se pregunte explícitamente (`x == null`).
- **Campos calculados** (`total: decimal = precio * cantidad`): no se guardan, aparecen en JSON, listados y CSV; no se pueden enviar, filtrar ni ordenar.
- **Flujos de estado** (`flow campo { a -> b, c }`): el estado inicial es el `default`; `PUT` solo admite las transiciones declaradas (mensaje con las opciones válidas), los estados sin salida son finales; también rige al importar CSV. **Acciones** `on <estado> set <campo> = <expresión>` al entrar en un estado, con tipos comprobados al leer el archivo; prevalecen sobre un valor enviado a mano y se evalúan antes que las reglas `check`.
- **Usuarios y roles** (`roles a, b` + `access { read|create|update|delete|enter … }` por modelo): `dpx users add|list|token|passwd|remove`; **entran con usuario y contraseña** (PBKDF2-HMAC-SHA256, 120 000 iteraciones, sal propia; sesiones de 12 h que se cierran al salir, al cambiar la contraseña o al borrar al usuario) o con un token de API por usuario (256 bits, solo su hash en la base); token maestro `DPX_TOKEN` equivalente a `admin`; `401`/`403` con el mensaje de quién sí puede; `GET /_me`; cerrado por defecto si el archivo declara permisos y no hay usuarios; `enter <estado>` para restringir transiciones por rol.
- **Límite de intentos de inicio de sesión:** 5 fallos de un usuario o 10 de una IP bloquean 15 s → 15 min (`429` + `Retry-After`); un usuario inexistente responde igual y tarda lo mismo que uno real.
- **Resúmenes:** `GET /api/<ruta>/summary` con `group` (por día/mes/año en fechas), `sum`, `avg`, `min`, `max`, `order`, `limit` y los filtros del listado; botón **Resumen** con barras en el panel; respeta permisos; no admite campos calculados.
- **Copias de seguridad:** `dpx backup` (consistente con el servidor en marcha, verificada, no sobrescribe, `--keep`, `--check`) y automáticas con `--backup-every`/`--backup-keep`.
- **`dpx prompt`** / `docs/PARA_IA.md`: guía para que cualquier IA escriba el `.dpx`; todos sus ejemplos se validan en las pruebas.
- **Reglas entre registros:** `unique (a, b)` (el `409` nombra los campos) y `no_overlap inicio, fin per … ignoring estado … message` (rangos semiabiertos, atómico: 24 peticiones simultáneas por el mismo hueco dejan entrar una; rige en `PUT` y en la importación CSV).
- Relaciones con claves foráneas reales, CSV (exportar e importar todo o nada), filtros por igualdad y rango, panel, documentación interactiva, OpenAPI 3.0, cliente TypeScript, recarga en vivo con migración aditiva.
- `dpx check --json` y lectura por stdin; **extensión de VS Code 0.4.0** con errores en vivo, autocompletado (incluido dentro de `flow`, `access`, `no_overlap` y `unique`), ayuda al pasar el cursor y vista previa.
- **Pruebas:** 221 unitarias (parser, expresiones, flujos, roles, fechas, JSON, SHA-256, HMAC y PBKDF2 con vectores oficiales y contra Python), 337 de extremo a extremo (CRUD, validación, relaciones, CSV, reglas, flujos, usuarios y permisos, solapes y carrera de 24 reservas simultáneas, **contraseñas, sesiones que caducan, bloqueo por intentos, migración de una base de la 0.9, resúmenes en todos los tipos de campo, copias de seguridad manuales y automáticas, guía para IA**, inyección SQL, entradas hostiles, CLI, cliente TypeScript) y 38 de la extensión. Las dos primeras baterías se ejecutaron también con AddressSanitizer y UBSan, sin hallazgos.
- **Navegador (Chromium):** el panel con roles (tres sesiones a la vez: botones distintos por rol), el flujo de estados, el error de solape bajo el campo, y en la 0.10 el **formulario de usuario y contraseña** (error dentro del diálogo sin cerrarlo, entrada, chip de sesión, *Salir* que vuelve a pedir acceso) y el **resumen con barras** (por estado y por fecha, con su selector de granularidad); sin errores de JavaScript.

## No verificado todavía

- **La extensión dentro de un VS Code real:** el autocompletado, la ayuda y la vista previa (un `iframe` a `localhost` en un *webview*, sujeto a la política de seguridad del editor) solo se probaron a nivel de lógica, no en el editor.
- Compilación en macOS, con CMake y los workflows `ci.yml` y `release.yml` (los validará GitHub).
- Tipado estricto del cliente TypeScript con `tsc` (se verificó su ejecución real con Node 22).
- `clients/typescript/hooks.ts` (React) viene del repo original y no se ha ejecutado.
- Windows nativo (usa WSL), Safari y Firefox.

## Qué falta para que sea realmente útil

Ordenado por lo que más frena a una persona o un negocio reales:

1. **Windows nativo.** Hoy hay que instalar WSL, y eso aleja a quien no programa. Requiere portar los sockets a Winsock, el generador de números aleatorios y compilar SQLite incluido en el proyecto. Aún sin hacer: **es la barrera número uno** y no se puede verificar sin una máquina o un CI con Windows.
2. **Despliegue.** Imagen Docker, guía de HTTPS con un proxy (Caddy/nginx) y un servicio que arranque solo. Sin HTTPS no debe salir de tu red.
3. **Trabajo diario en el panel.** Filtros por campo (hoy solo búsqueda de texto), listados anidados (los pedidos de un cliente) y borrado en cascada.
4. **Salidas hacia fuera.** Informes imprimibles o PDF y avisos (correo, WhatsApp).
5. **IA integrada.** `dpx ask` y Detoprox Studio. Mientras tanto, `dpx prompt` permite usar la IA que ya tengas.
6. **Probarlo con gente real.** Ninguna de las funciones se ha usado todavía por una persona que no sea quien lo desarrolla; es lo que más información aportaría.

## Límites conocidos

- **Seguridad:** sin TLS (HTTP en claro), sin registro de auditoría, sin doble factor ni «olvidé mi contraseña» (un administrador la fija por CLI), los tokens de API no caducan, el límite de intentos vive en memoria y **detrás de un proxy inverso el límite por IP bloquearía a todos a la vez**; un atacante que conozca un usuario puede bloquearlo unos minutos; el esquema (`/_schema`, `/openapi.json`, `/client.ts`) es público y revela modelos, roles y permisos; permisos por rol y modelo, no por registro. Un archivo sin permisos ni usuarios sigue abierto. Ver [SECURITY](../SECURITY.md).
- **Flujos:** las transiciones pueden restringirse por rol (`enter`) pero no dependen de otros registros; no hay condiciones por transición (`pagado -> enviado` solo si…: se puede lograr con un `check`); `enter` no restringe el estado inicial al crear (lo gobierna `create`); un estado sin transiciones definidas es final; un campo `enum` solo admite un flujo.
- **Reglas:** cada `check` ve solo el registro que se guarda; las reglas entre registros son únicamente `unique(...)` y `no_overlap` (no hay sumas ni conteos sobre otros registros, como «máximo 3 reservas por huésped»); no hay aritmética de fechas; `no_overlap` compara fechas como texto ISO (usa un solo formato); `upper` y `lower` cubren ASCII y Latin-1 (á, ñ, ü…), no otros alfabetos.
- **Calculados:** no se pueden ordenar, filtrar ni buscar; se calculan al responder.
- Sin listados anidados ni borrado en cascada, una conexión SQLite serializada, sin keep-alive HTTP, solo POSIX.

## Historial

- **0.10.0:** inicio de sesión con contraseña y sesiones, límite de intentos, resúmenes, copias de seguridad, `dpx prompt`.
- **0.9.0:** usuarios y roles, permisos por acción y por estado, `unique(...)`, `no_overlap`, `dpx users`, extensión 0.4.0.
- **0.8.0:** flujos de estado, acciones `on … set`, panel con botones de transición, extensión 0.3.0.
- **0.7.0:** expresiones, `check`, campos calculados, token, extensión 0.2.0.
- **0.6.0:** `.dpx`, relaciones, `date`/`datetime`/`enum`, CSV, `check --json`, extensión de VS Code, comunidad.
- **0.5.1:** plural en español en las rutas.
- **0.5.0:** primera versión que ejecuta lo que documenta (la 0.4.2 describía capacidades que el código no tenía). Ver [CHANGELOG](../CHANGELOG.md).
