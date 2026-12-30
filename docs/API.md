# Referencia de la API REST

Para un modelo `Producto` (ruta `productos`). Todas las respuestas son JSON (`UTF-8`), salvo `204`.

| Método | Ruta | Descripción | Éxito |
|---|---|---|---|
| GET | `/api/productos` | listar | 200 |
| POST | `/api/productos` | crear | 201 + `Location` |
| GET | `/api/productos/{id}` | obtener | 200 |
| PUT | `/api/productos/{id}` | actualizar **solo los campos enviados** | 200 |
| DELETE | `/api/productos/{id}` | eliminar | 204 |

| POST | `/api/productos/import` | importar CSV con encabezado (todo o nada, máx. 5000 filas) | 201 `{"inserted":N}` |

Utilidades: `GET /` (panel), `/docs`, `/openapi.json`, `/client.ts`, `/health`.

## Listado

| Parámetro | Descripción |
|---|---|
| `limit` | 1–200 (por defecto 20; mayores se limitan a 200) |
| `offset` | desplazamiento |
| `search` | busca (`LIKE`, sin distinguir mayúsculas en ASCII) en todos los campos `text` |
| `order` | `campo`, `-campo` o `campo:desc`; solo campos del modelo o `id` |
| `<campo>` | filtro por igualdad exacta, p. ej. `?activo=true&precio=12.5` |
| `<campo>_gte`, `<campo>_lte` | rango (mayor/menor o igual) para `int`, `decimal`, `date`, `datetime`, p. ej. `?fecha_gte=2026-01-01&fecha_lte=2026-12-31` |
| `format` | `json` (por defecto) o `csv`: descarga todo el resultado filtrado (hasta 100000 filas) |

```json
{ "data": [ { "id": 1, "nombre": "Café", "precio": 12.5, "stock": 0, "activo": true } ],
  "total": 25, "limit": 20, "offset": 0 }
```

## Flujos de estado

Si el modelo declara un `flow`, `POST` exige el estado inicial y `PUT` solo admite las transiciones declaradas (ver [LANGUAGE](LANGUAGE.md#flujos-de-estado)). Los rechazos son `422 validation` con el campo de estado en `details`, p. ej. `no se puede pasar de 'nuevo' a 'enviado'. Desde 'nuevo' se puede ir a: pagado, cancelado.`. `GET /_schema` lista por modelo `flows` (`initial`, `next`, `final`, `actions`) para construir interfaces.

## Resumen (totales y agrupación)

`GET /api/<ruta>/summary` — requiere permiso `read`. Acepta los **mismos filtros y la misma búsqueda** que el listado, más:

| Parámetro | Descripción |
|---|---|
| `group` | campo por el que agrupar; en `date`/`datetime` admite `:day`, `:month` o `:year` (p. ej. `creado:month`). Sin `group`, una sola fila con los totales |
| `sum`, `avg` | campos numéricos (`int`, `decimal`), separados por comas |
| `min`, `max` | campos numéricos o de fecha |
| `order` | `group` (por defecto), `count` o una métrica pedida (`sum_total`); `-` para descendente |
| `limit` | máximo de grupos (1–1000, por defecto 100) |

```json
{ "group": "estado", "by": null,
  "rows": [ { "estado": "pagado", "count": 2, "sum_total": 345 }, { "estado": "nuevo", "count": 3, "sum_total": 150.5 } ],
  "total": { "count": 5, "sum_total": 495.5 } }
```

Se puede agrupar y calcular (`sum`, `avg`, `min`, `max`) tanto sobre campos guardados como sobre **campos calculados** (desde la `1.1.0`). `total` siempre refleja todo lo filtrado, aunque `limit` recorte los grupos.

## Errores

Formato uniforme:

```json
{ "error": { "code": "validation", "message": "datos inválidos",
             "details": [ { "field": "precio", "message": "debe ser ≥ 0" } ] } }
```

| Estado | `code` | Cuándo |
|---|---|---|
| 400 | `invalid_json`, `invalid_param`, `invalid_id` | cuerpo/parámetros mal formados |
| 401 | `unauthorized` | falta el token o es incorrecto (cuando hay token maestro, usuarios o permisos declarados) |
| 403 | `forbidden` | tu rol no puede hacer la operación o pasar a ese estado; el mensaje lista los roles permitidos |
| 429 | `too_many_attempts` | demasiados intentos fallidos de inicio de sesión; `Retry-After` indica los segundos |
| 404 | `not_found` | recurso o registro inexistente |
| 405 | `method_not_allowed` | método no soportado (cabecera `Allow`) |
| 409 | `conflict` | valor duplicado en un campo `unique` o en un `unique(a, b)` (el mensaje nombra los campos) |
| 409 | `in_use` | `DELETE` de un registro al que otros apuntan (`ref`) |
| 422 | `import_failed` | CSV con errores: `details` trae `row`, `field` y `message`; no se importó nada |
| 422 | `invalid_reference` | una referencia apunta a un registro inexistente (condición de carrera) |
| 400 | `invalid_csv` | CSV vacío o con comillas sin cerrar |
| 413 | | cuerpo > 1 MiB |
| 422 | `validation` | datos inválidos (con `details` por campo) |
| 431 | | cabeceras > 16 KiB |
| 500 | `db_error` | error interno (detalle solo en el log del servidor) |

## Autenticación y permisos

La API exige sesión si el servidor tiene un token maestro (`--token T` o `DPX_TOKEN`, mínimo 16 caracteres; `dpx token` lo genera), si hay usuarios (`dpx users add`), o si el archivo declara `roles` o `access`. Se envía `Authorization: Bearer <token>`. Sin un token válido: `401` con `WWW-Authenticate: Bearer`. Si tu rol no puede hacer la operación: `403 forbidden`, con el mensaje de quién sí puede.

| Operación | Acción de permiso |
|---|---|
| `GET` (listar, obtener, `?format=csv`) | `read` |
| `POST` (crear, `…/import`) | `create` |
| `PUT` | `update` (y `enter <estado>` si cambia a ese estado) |
| `DELETE` | `delete` |

`GET /_me` devuelve quién eres y qué puedes hacer (lo usa el panel para ocultar acciones):

```json
{ "auth": true, "name": "ana", "role": "recepcion", "super": false,
  "can": { "reservas": { "read": true, "create": true, "update": true, "delete": false, "denyEnter": ["cancelada"], "ownerField": "creado_por", "ownOnly": ["read", "update"] } } }
```

**Inicio de sesión (para personas):** `POST /_login` con `{"user": "ana", "password": "…"}` devuelve `{"token", "expires", "name", "role"}`; ese `token` se usa como cualquier otro (`Authorization: Bearer …`) hasta que caduca (12 h por defecto, `--session-hours`). `POST /_logout` lo cierra. Un fallo siempre responde igual (`401 usuario o contraseña incorrectos`, exista o no el usuario). Tras 5 fallos de un usuario (o 10 de una IP) responde `429 too_many_attempts` con `Retry-After` en segundos. La contraseña se fija con `dpx users passwd`.

El token maestro equivale a `admin` (`"super": true`). Públicos: el panel (`/`), `/docs`, `/openapi.json`, `/client.ts`, `/_schema`, `/_status` y `/health` (no contienen datos, **pero sí la estructura: modelos, campos, nombres de rol y permisos**). `OPTIONS` (CORS) no exige token.

```bash
dpx users add ana app.dpx --role recepcion      # imprime el token una sola vez
curl -H "Authorization: Bearer $TOKEN" http://127.0.0.1:3000/api/reservas
```

## Reglas entre registros y permisos por registro (`1.2.0`)

Un `no_overlap`, `max_count` o `max_sum` incumplido devuelve `422 validation` con `details: [{"field": "<campo>", "message": "…"}]`; en una importación CSV, `422 import_failed` con la fila. Cuando un rol solo tiene `read own`, `update own` o `delete own`, los listados, resúmenes, CSV y rutas anidadas filtran automáticamente por el campo `owner` del usuario actual, y los accesos o cambios de propietario ajenos devuelven `403 forbidden`. Las condiciones `on [desde ->] estado require cond` devuelven `422 validation` si evalúan a falso o `null`. Ver [LANGUAGE](LANGUAGE.md#reglas-entre-registros).

## Campos calculados y reglas

Las respuestas incluyen los campos calculados (en el orden declarado, después de los guardados). Enviarlos en `POST`/`PUT` da `422`. Desde la `1.1.0`, sí se puede ordenar, filtrar y agrupar/agregar (`summary`) por ellos. Las reglas `check` incumplidas devuelven `422 validation` con un elemento en `details` por regla (`field` vacío si es una regla del modelo).

## Rutas anidadas (`1.0`)

`GET /api/<padre>/<id>/<hijo>[?via=<campo>]` lista los registros hijos que referencian al registro padre (soporta paginación, `search`, `order`, filtros y `format=csv`). Si el hijo tiene más de una relación `ref` hacia el padre, indica `?via=<campo>`. Exige permiso `read` tanto en el padre como en el hijo.

## Cambio de contraseña y auditoría (`1.0`)

- **`POST /_password`** (requiere sesión de usuario): `{"currentPassword": "…", "newPassword": "…"}`. Revoca sesiones previas y devuelve una sesión nueva `{token, expires, name, role}`.
- **`GET /api/_audit`** (`?limit=50&offset=0&actor=…&action=…&resource=…`): lista el registro persistente de auditoría (solo `admin` cuando hay autenticación activa).

## Seguridad

Autenticación por contraseñas (PBKDF2), sesiones con caducidad (`--session-hours`), tokens de API con caducidad opcional (`--expires-days`), `--trust-proxy` para límite de intentos e IP de auditoría detrás de proxy inverso, `--private-schema` para proteger `/_schema`, `/openapi.json` y `/client.ts`, y `--cors <origen>` para restringir CORS (con `Vary: Origin`). Por defecto escucha solo en `127.0.0.1`. Ver [SECURITY](../SECURITY.md) y [DEPLOY](DEPLOY.md).
