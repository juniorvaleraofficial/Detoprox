# Política de seguridad

## Versiones con soporte

Detoprox `1.0.x` recibe correcciones de seguridad sobre la rama principal.

## Cómo reportar una vulnerabilidad

**No abras un issue público.** Usa el aviso privado de GitHub (**Security → Report a vulnerability**) en el repositorio correspondiente. Incluye:

- versión de `dpx` (`dpx version`) y sistema operativo;
- pasos para reproducirlo (archivo `.dpx` y petición HTTP);
- impacto estimado.

## Controles de seguridad implementados en Detoprox 1.0

- **Autenticación y contraseñas:** PBKDF2-HMAC-SHA256 con 120 000 iteraciones y sal aleatoria de 128 bits (`BCryptGenRandom` en Windows, `/dev/urandom` en POSIX). Comparación en tiempo constante. Cálculo PBKDF2 también cuando el usuario no existe para evitar enumeración por tiempo.
- **Sesiones y tokens:** sesiones aleatorias de 256 bits guardadas solo como hash SHA-256 en `_dpx_sessions`, con caducidad configurable (`--session-hours`, por defecto 12 h). Los tokens de API se muestran una única vez, se guardan como hash SHA-256 y admiten caducidad (`--expires-days`). Cambio de contraseña de autoservicio (`POST /_password`) y administrativo (`dpx users passwd`) que revocan todas las sesiones previas.
- **Límite de intentos compatible con proxy:** 5 fallos por usuario o 10 por IP activan bloqueo exponencial (`15 s` hasta `15 min`, HTTP `429 Too Many Requests` + `Retry-After`). Con `--trust-proxy` (o `DPX_TRUST_PROXY=1`), usa el primer valor de `X-Forwarded-For` / `X-Real-IP`; sin ese flag, usa estrictamente la IP TCP para impedir suplantación de cabeceras.
- **Auditoría persistente:** tabla `_dpx_audit` (nunca guarda contraseñas ni tokens) registrando `login`, `login_failed`, `logout`, `password_change`, `create`, `update`, `transition`, `delete` e `import` con marca UTC, actor, rol, IP, recurso e ID. Consultable en `GET /api/_audit` (solo `admin` cuando hay auth) y `dpx audit`.
- **Protección de Detoprox Studio:** deshabilitado por defecto en `dpx run` (devuelve `404`). Cuando se activa con `dpx studio` o `--studio`, exige la cabecera `X-DPX-Studio: 1` (bloqueo CSRF: no se expone en `Access-Control-Allow-Headers`) y, si hay autenticación activa, exige rol `admin` en `/_studio/source`, `/_studio/save` y `/_studio/ask`.
- **Esquema privado y CORS configurable:** `--private-schema` (`DPX_PRIVATE_SCHEMA=1`) protege `/_schema`, `/openapi.json` y `/client.ts` con `401`. `--cors <origen>` (`DPX_CORS`) restringe `Access-Control-Allow-Origin` y añade `Vary: Origin`.
- **Cabeceras y endurecimiento HTTP:** `X-Content-Type-Options: nosniff`, `X-Frame-Options: SAMEORIGIN`, `Referrer-Policy: same-origin`, códigos HTTP reales (`401 Unauthorized`, `403 Forbidden`, `429 Too Many Requests`), límites de cuerpo (1 MiB), cabeceras (16 KiB), conexiones (128) y timeouts.
- **Base de datos y CSV:** SQL siempre parametrizado; identificadores validados por el parser; borrado `on_delete` y `no_overlap` ejecutados atómicamente en SQLite; exportación CSV neutralizando fórmulas (`=`, `+`, `-`, `@`, tab, CR); importación CSV transaccional todo o nada.

## Limitaciones conocidas (despliegue seguro)

- **Sin TLS integrado:** pon Detoprox detrás de un proxy inverso con HTTPS (ver `deploy/Caddyfile` y `deploy/nginx.conf` en [docs/DEPLOY.md](docs/DEPLOY.md)) antes de exponerlo fuera de localhost o tu red privada.
- **Límite de intentos en memoria:** los contadores de fuerza bruta se reinician al reiniciar el servidor.
- **Permisos por rol y modelo, no por registro:** no existe filtrado automático «solo registros del usuario creador».
- **Sin 2FA ni correo de recuperación:** el administrador restablece contraseñas mediante `dpx users passwd`.
- **Cerrado si declaras permisos, abierto si no:** un archivo sin `roles`, `access`, usuarios ni `DPX_TOKEN` deja la API abierta en `127.0.0.1`.
