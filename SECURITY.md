# Política de seguridad

## Versiones con soporte

Solo la última versión publicada recibe correcciones de seguridad (Detoprox aún está antes de la 1.0).

## Cómo reportar una vulnerabilidad

**No abras un issue público.** Usa el aviso privado de GitHub: pestaña **Security → Report a vulnerability** del repositorio https://github.com/detoprox/Detoprox. Incluye:

- versión de `dpx` (`dpx version`) y sistema operativo;
- pasos para reproducirlo, idealmente con un archivo `.dpx` y la petición HTTP;
- el impacto que crees que tiene.

Intentaremos confirmar la recepción en pocos días y corregir según la gravedad. Reconoceremos tu aporte en el `CHANGELOG` si lo deseas.

## Qué es una vulnerabilidad aquí

Por ejemplo: inyección SQL, lectura o escritura fuera de lo permitido, caída del servidor con una petición, acceso a archivos del sistema, ejecución de código, fugas de información interna.

## Lo que Detoprox 0.x **no** hace (no es una vulnerabilidad, es una limitación conocida)

- **Cómo se entra.** (1) **Usuario y contraseña** en el panel: la contraseña (mínimo 10 caracteres) se guarda solo como **PBKDF2-HMAC-SHA256 con 120 000 iteraciones y sal propia**; al entrar se crea una **sesión** (token aleatorio de 256 bits, guardado solo como hash SHA-256 en `_dpx_sessions`) que **caduca** a las 12 h (`--session-hours`) y se cierra al hacer *Salir*, al cambiar la contraseña o al borrar el usuario. (2) **Token de API por usuario** (`dpx users add`, 256 bits, solo su hash en la base de datos; se muestra una vez), para scripts y programas. (3) **Token maestro** (`DPX_TOKEN` o `--token`, mínimo 16 caracteres, equivale a `admin`). Los permisos se declaran por modelo (`access`) y se hacen cumplir en el servidor; el panel solo oculta botones por comodidad. Revocar un usuario o una sesión vale al instante.
- **Lo que esa autenticación NO ofrece:** **sin TLS** los tokens, sesiones y contraseñas viajan en claro por HTTP (ponlo detrás de un proxy con HTTPS si sale de tu máquina); **no hay registro de auditoría** de quién hizo qué; **los tokens de API no caducan** (las sesiones sí); **no hay doble factor ni flujo de «olvidé mi contraseña»** (un administrador la fija con `dpx users passwd`); la política de contraseñas es solo la longitud mínima (no comprueba contraseñas filtradas ni comunes); el panel guarda la sesión en `sessionStorage` de la pestaña (cualquier script que corriera en esa página podría leerla); `--token` queda visible en la lista de procesos (usa la variable de entorno); los tokens de API se muestran una sola vez y **no se pueden recuperar** (solo renovar).
- **Límite de intentos de inicio de sesión:** 5 fallos de un usuario (o 10 desde una misma IP) bloquean el acceso 15 s, luego 30 s, 60 s… hasta 15 minutos; se responde `429` con `Retry-After`. **Salvedades:** el estado vive en memoria (se reinicia con el servidor); un atacante que conozca un nombre de usuario puede **bloquearlo temporalmente** (denegación de servicio acotada); y la IP que se usa es la de la conexión TCP, así que **detrás de un proxy inverso todos los clientes comparten la IP del proxy** y el límite por IP los bloquearía a todos a la vez (el límite por usuario sigue funcionando). Los tokens de API, al ser de 256 bits aleatorios, no necesitan límite.
- **Cerrado por defecto, pero abierto si no declaras nada.** Si el archivo declara `roles` o `access` y no hay usuarios ni token, la API rechaza todo. Un archivo **sin** permisos, sin usuarios y sin token deja la API **abierta** a quien alcance el puerto: por eso escucha solo en `127.0.0.1` por defecto y `--host 0.0.0.0` lo advierte.
- **Estructura pública:** el panel, `/docs`, `/openapi.json`, `/client.ts`, `/_schema`, `/_status` y `/health` no exigen sesión. No contienen datos, pero **sí revelan la estructura: modelos, campos, nombres de rol y quién puede hacer qué**. Si eso es sensible, no expongas el servidor sin un proxy que filtre esas rutas.
- **Los permisos son por rol y por modelo, no por registro:** no existe «solo el creador puede editar su registro». Los roles de un usuario se guardan en la base de datos; si quitas un rol de `roles`, sus usuarios siguen existiendo (`dpx users list` lo marca) pero ya no tienen permisos declarados.
- CORS está abierto (`*`) para facilitar el desarrollo.
- HTTP sin TLS: usa un proxy inverso con HTTPS si sale de tu máquina.

## Medidas actuales

Contraseñas con PBKDF2-HMAC-SHA256 (verificado contra la implementación de referencia) y sal propia; comparaciones de hash en tiempo constante; un usuario inexistente tarda lo mismo en responder que uno real (no se puede averiguar quién existe); mismo mensaje de error para usuario inexistente, sin contraseña o contraseña incorrecta; respuestas de inicio de sesión sin caché; tokens y sesiones guardados solo como hash SHA-256 y generados desde `/dev/urandom`; permisos comprobados en el servidor en cada petición; SQL siempre parametrizado; nombres de campo validados por el parser y listas blancas en `order`; límites de cuerpo (1 MiB), cabeceras (16 KiB), conexiones (128) y tiempos de espera; exportación CSV que neutraliza fórmulas de hojas de cálculo; importación transaccional (todo o nada). Las expresiones no pueden ejecutar código ni acceder a archivos o a la red (solo operan sobre los valores del registro). Pruebas con AddressSanitizer y UBSan.

## Pendiente (ver ROADMAP)

Registro de auditoría, caducidad de los tokens de API, doble factor y recuperación de contraseña, límite de intentos persistente y compatible con proxies, permisos por registro, proteger también las rutas de esquema cuando hay autenticación, TLS integrado o guía de proxy, pruebas de *fuzzing*, binarios firmados y lista de dependencias (SBOM).
