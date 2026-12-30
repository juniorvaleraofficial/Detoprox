# Referencia del lenguaje `.dpx`

Un archivo `.dpx` declara una app y sus modelos. (Los `.dtp` de la 0.5 se siguen aceptando con un aviso de desuso.) Los comentarios empiezan con `#` o `//`.

```
app Inventario            # nombre (opcional)
db "inventario.db"        # archivo SQLite (opcional; por defecto detoprox.db)

model Producto {
  nombre: text required minlen(2)
  precio: decimal min(0)
  stock:  int default 0
}
```

## Modelos

Cada `model` crea una tabla y un recurso REST. La ruta es el nombre en minúsculas en plural español: vocal → `+s` (`Producto` → `/api/productos`), consonante → `+es` (`Proveedor` → `/api/proveedores`), `z` → `ces` (`Luz` → `/api/luces`), y si ya termina en `s` se deja igual (`Clientes` → `/api/clientes`). Cada modelo recibe un `id` entero automático (no puedes declarar un campo llamado `id`).

## Tipos

| Tipo | Alias | JSON | SQLite |
|---|---|---|---|
| `int` | `integer` | entero | INTEGER |
| `text` | `string` | texto | TEXT |
| `decimal` | `float`, `number` | número | REAL |
| `bool` | `boolean` | `true`/`false` | INTEGER |
| `date` | — | `"2026-03-01"` | TEXT |
| `datetime` | — | `"2026-03-01T14:30"` | TEXT |
| `enum("a","b")` | — | uno de los valores | TEXT |
| `ref Modelo` | — | id (entero) del otro modelo | INTEGER + clave foránea |

## Anotaciones

Van después del tipo, en cualquier orden.

| Anotación | Aplica a | Efecto |
|---|---|---|
| `required` | todos | obligatorio; no admite `null` ni (en `text`) cadena vacía |
| `unique` | todos | valor único; duplicados responden `409` |
| `default <valor>` | todos | valor al crear si no se envía (`default 0`, `default true`, `default "x"`) |
| `min(n)` / `max(n)` | `int`, `decimal` | rango numérico |
| `minlen(n)` / `maxlen(n)` | `text` | longitud en caracteres (no bytes) |
| `check <condición> [message "…"]` | todos | regla de validación (ver abajo) |

Los campos no `required` aceptan `null`.

## Fechas, enum y relaciones

```
model Pedido {
  cliente:  ref Cliente required
  estado:   enum("nuevo", "pagado", "enviado") default "nuevo"
  entrega:  datetime
}
```

- **`date`** es `AAAA-MM-DD` (se comprueban mes, día y años bisiestos). **`datetime`** es ISO 8601: `AAAA-MM-DDTHH:MM[:SS][Z|±HH:MM]`.
- **`enum(...)`**: solo se aceptan esos valores; en el panel es un menú desplegable. Puede llevar `default`.
- **`ref Modelo`**: guarda el `id` de un registro del otro modelo (puede declararse antes o después, incluso apuntar al mismo modelo). La API comprueba que exista (error por campo, `422`); **no se puede borrar** un registro del que otros dependen (`409 in_use`). En el panel es un selector con nombres. No admite `default`.

## Reglas (`check`) y campos calculados

```
model Reserva {
  inicio:       date required
  fin:          date required check fin > inicio message "la salida debe ser posterior a la entrada"
  noches:       int required min(1)
  precio_noche: decimal required min(0)
  descuento:    decimal default 0 check descuento >= 0 and descuento <= 50

  # Campos calculados: no se guardan, se calculan al responder.
  subtotal: decimal = noches * precio_noche
  total:    decimal = round(subtotal * (1 - descuento / 100), 2)

  # Regla del modelo (en una línea nueva).
  check noches <= 365 message "máximo 365 noches"
}
```

**Reglas.** `check <condición> [message "texto"]`. Se evalúan al crear y al actualizar; en un `PUT` se evalúan sobre el registro completo (lo guardado más lo enviado). Si fallan varias, se informan todas juntas (`422`, con el campo y el mensaje). Sin `message`, el error dice «no cumple la regla: <texto de la regla>». Si la validación de tipos de los campos ya falló, las reglas no se evalúan. Escrita al final de la línea de un campo atribuye el error a ese campo; en una línea nueva es una regla del modelo.

**Campos calculados.** `nombre: tipo = expresión` con tipo `int`, `decimal`, `text` o `bool`. No se guardan (no crean columnas), aparecen en las respuestas, los listados y el CSV, y se recalculan en cada lectura. Solo pueden usar campos **declarados antes** (así no hay ciclos), no admiten anotaciones, no se pueden enviar (`422`) y la importación CSV ignora sus columnas. Desde la `1.1.0`, sí se pueden **filtrar** (`?campo=valor`, `_gte`/`_lte`), **ordenar** (`?order=campo`) y usar en **resúmenes** (`GET /api/<ruta>/summary`). Un resultado `int` se redondea al entero más cercano.

**Valores vacíos.** Si un campo usado está vacío (`null`), la operación da vacío y **la regla no falla** (como un `CHECK` de SQL). Para exigir un valor usa `required`. `campo == null` y `campo != null` sí comprueban si está vacío. En `and`/`or` el resultado es verdadero o falso cuando ya se puede decidir, aunque el otro lado esté vacío. La división o el resto por cero dan vacío.

**Tipos de las expresiones:** número (`int`, `decimal`, `ref`), texto (`text`, `date`, `datetime`, `enum`) y verdadero/falso (`bool`). `+` suma números o une textos; los demás operadores aritméticos solo aceptan números; `< <= > >=` comparan dos números o dos textos (las fechas ISO se comparan bien como texto); `==` y `!=` exigen el mismo tipo; `and`, `or` y `not` exigen condiciones. Los errores de tipos se reportan al leer el archivo.

| Función | Resultado |
|---|---|
| `len(texto)` | número de caracteres |
| `lower(texto)`, `upper(texto)` | minúsculas / mayúsculas (solo letras ASCII) |
| `contains(texto, parte)`, `startswith(texto, prefijo)` | verdadero/falso |
| `abs(n)`, `min(a, b)`, `max(a, b)` | número |
| `round(n)`, `round(n, decimales)` | redondeo (0 a 15 decimales) |
| `if(condición, a, b)` | `a` o `b` (mismo tipo) |
| `today()` | fecha de hoy en UTC (`AAAA-MM-DD`) |

Precedencia, de menor a mayor: `or` · `and` · `not` · comparaciones (sin encadenar) · `+ -` · `* / %` · `-` unario.

Palabras reservadas en expresiones: `and`, `or`, `not`, `true`, `false`, `null`; no pueden ser nombres de campo.

## Flujos de estado

Un `flow` limita **cómo cambia** un campo `enum`: solo se permiten las transiciones declaradas. Es lo que hace falta para pedidos, tickets, solicitudes…

```
model Pedido {
  estado:    enum("nuevo", "pagado", "enviado", "entregado", "cancelado") default "nuevo"
  pagado_en: date

  flow estado {
    nuevo   -> pagado, cancelado
    pagado  -> enviado, cancelado
    enviado -> entregado

    on pagado set pagado_en = today()
  }
}
```

- **Estado inicial** = el `default` del campo. Al crear (también al importar CSV) solo se acepta ese estado.
- **Transiciones:** al actualizar, el estado solo puede pasar a uno de los destinos declarados desde el estado actual; de lo contrario `422` con el mensaje «no se puede pasar de 'nuevo' a 'enviado'. Desde 'nuevo' se puede ir a: pagado, cancelado.». Mantener el mismo estado siempre se permite. Un estado sin salida (`entregado`, `cancelado`) es **final**.
- **Acciones `on <estado> set <campo> = <expresión>`:** se ejecutan al **entrar** en ese estado (incluido el inicial al crear), en el orden escrito y cada una ve el resultado de la anterior. La acción **prevalece** sobre un valor enviado a mano para ese campo, y su resultado pasa por la misma validación que cualquier otro valor (si no es válido, `422`). Las reglas `check` se evalúan **después** de los flujos.
- Los estados se escriben como identificador (`nuevo`) o entre comillas si tienen espacios (`"en proceso"`).
- Una fila sin estado previo (por ejemplo, porque el campo se añadió después) puede pasar a cualquier estado.
- El estado no puede quedar vacío (`null`).
- En el panel, cada fila muestra **botones de transición** (`→ pagado`) y el formulario de edición solo ofrece el estado actual y sus destinos.
- El cliente TypeScript exporta las transiciones como `PedidoFlows` y la documentación OpenAPI las describe en el campo.

## Usuarios, roles y permisos

```
roles recepcion, limpieza, gerente           # admin existe siempre y puede todo

model Reserva {
  ...
  access {
    read   any                               # cualquier usuario con sesión
    create recepcion, gerente
    update recepcion, gerente
    delete gerente
    enter  cancelada gerente                 # solo el gerente puede pasar a «cancelada»
  }
}
```

- Los **usuarios** se crean desde la terminal y cada uno recibe **su propio token**, que se muestra una sola vez: `dpx users add ana app.dpx --role recepcion`. Otros comandos: `users list`, `users token <nombre>` (renueva el token) y `users remove <nombre>` (su acceso se corta al instante, sin reiniciar). En la base de datos solo se guarda el **hash SHA-256** del token.
- Se entra con `Authorization: Bearer <token>`; el panel lo pide y muestra quién eres (`ana · recepcion`). Además sigue existiendo el **token maestro** `DPX_TOKEN` (0.7), que equivale a `admin`.
- **Acciones:** `read` (listar, ver, exportar CSV), `create` (crear, importar CSV), `update` (actualizar y hacer transiciones de un `flow`) y `delete`. `enter <estado>` añade una restricción **extra** a quien ya puede `update`: solo esos roles pueden pasar a ese estado.
- **Qué pasa con lo que no escribes:** una acción que no aparece en `access` es **solo para admin**. Si el archivo declara `roles`, un modelo sin bloque `access` también es solo para admin. Sin `roles` declarados, cualquier usuario con sesión puede todo en los modelos sin `access`.
- **Cerrado por defecto:** si el archivo declara `roles` o `access` y no hay usuarios ni token, la API rechaza todo (`401`) y `dpx run` lo avisa. Crear el primer usuario de una app que no declara permisos también empieza a exigir token.
- Respuestas: `401` sin sesión válida; `403` si tu rol no puede (el mensaje dice quién sí). El panel oculta lo que tu rol no puede hacer (`GET /_me`).
- La ruta `/api/...` de cada operación lista sus roles en OpenAPI (`x-roles`), y el cliente TypeScript trae `me()`.

## Reglas entre registros

Un `check` solo ve el registro que se guarda. Para reglas que dependen de **otros registros** hay dos construcciones:

```
unique (habitacion, fecha, tarea)            # la combinación no puede repetirse (409 con los campos)

no_overlap entrada, salida per habitacion ignoring estado cancelada message "la habitación ya está reservada"
```

- **`unique(a, b, ...)`**: restricción única compuesta (se aplica en la base de datos). Los valores vacíos no chocan entre sí. Si ya hay datos repetidos al añadirla, el archivo se rechaza con un mensaje claro.
- **`no_overlap inicio, fin`**: rechaza (`422`, en el campo de inicio) un registro cuyo rango **[inicio, fin)** se solape con otro. Las reservas «pegadas» (la salida de una es la entrada de la siguiente) **no** chocan. `per campo, …` compara solo entre registros con los mismos valores en esos campos (p. ej. la misma habitación). `ignoring campo valor, …` excluye los registros en esos estados: no cuentan como conflicto y tampoco se les aplica la regla (una reserva cancelada libera la habitación). Si inicio, fin o algún campo de `per` está vacío, la regla no se aplica; si fin ≤ inicio no hay nada que solapar (usa un `check fin > inicio`).
- La comprobación y el guardado ocurren **juntos y de forma atómica**: dos peticiones simultáneas por el mismo hueco no pueden entrar las dos. En una importación CSV también se detectan los solapes entre las propias filas (error con el número de fila, y no entra nada).
- Con fechas de texto (`date`, `datetime`) se compara como texto ISO: usa siempre el mismo formato.

## Filtros y CSV

En `GET /api/<ruta>`: `?campo=valor` (igualdad) y, para `int`, `decimal`, `date` y `datetime`, `?campo_gte=` y `?campo_lte=` (rangos). `?format=csv` descarga el resultado filtrado como CSV (UTF-8 con BOM para Excel; las celdas que empiezan por `=`, `+`, `-`, `@` se prefijan con `'` para evitar inyección de fórmulas). `POST /api/<ruta>/import` importa un CSV con encabezado: la columna `id` se ignora, todo es **todo o nada** (si una fila falla no se importa ninguna) y los errores indican la fila.

## Errores

El parser indica archivo, línea y columna, y sugiere correcciones:

```
app.dpx:4:6 — tipo desconocido 'txt'. ¿quisiste decir 'text'? Tipos válidos: int, text, decimal, bool, date, datetime, enum, ref.
```

## Evolución del modelo (migración)

Al arrancar y en cada recarga, Detoprox crea las tablas que faltan y **añade** las columnas nuevas. **Nunca borra ni modifica** columnas existentes: si quitas o cambias un campo en el `.dpx`, la columna vieja queda en la base de datos sin usarse. Un campo nuevo marcado `required` no se aplica retroactivamente a las filas antiguas (quedarán en `null` hasta que las edites).

## Relaciones `on_delete`, funciones `1.0` y herramientas

- **Políticas de borrado:** en cualquier campo `ref` puedes añadir `on_delete restrict` (por defecto), `on_delete cascade` o `on_delete set_null` (incompatible con `required`). Se ejecutan dentro de una transacción con detección de ciclos.
- **Funciones de expresión (`1.0`):** `len`, `lower`, `upper`, `trim`, `contains`, `startswith`, `endswith`, `abs`, `round`, `min`, `max`, `if`, `coalesce`, `today`, `now`, `days_between`.
- **Herramientas integradas:** `dpx fmt [--write|--check]`, `dpx lsp`, `dpx studio`, `dpx ask`, `dpx audit`.

## Propiedad de registros, condiciones de flujo y reglas agregadas (`1.2.0`)

- **Permisos por registro (`owner` / `own`):** marca un campo `text` con `owner` (se asigna automáticamente al usuario de la sesión y solo `admin` puede reasignarlo). En `access { ... }`, `read own <roles>`, `update own <roles>` y `delete own <roles>` limitan las operaciones a los registros cuyo campo `owner` coincida con el usuario actual (incluidos listados, `summary`, CSV y rutas anidadas).
- **Condiciones en flujos (`require`):** dentro de `flow`, `on <estado> require <condición> [message "..."]` o `on <desde> -> <destino> require <condición> [message "..."]` bloquea la transición con `422` si la condición evalúa a falso o `null`.
- **Reglas agregadas del mismo modelo:** `max_count N [per ...] [ignoring campo val] [message "..."]` y `max_sum campo, N [per ...] [ignoring campo val] [message "..."]` validan atómicamente límites por grupo en `POST`, `PUT` e importación CSV.
- **Agregados entre modelos relacionados:** `child_count(ModeloHijo[, campo_ref])` y `child_sum(ModeloHijo, campo_num[, campo_ref])` están disponibles en campos calculados, reglas `check` y condiciones `require`.

## Contraseñas, resúmenes y copias

- **Contraseña:** `dpx users passwd <nombre> <archivo.dpx>` (mínimo 10 caracteres) o cambio de autoservicio en el panel (`POST /_password`). Los tokens de API admiten `--expires-days N`.
- **Resúmenes:** no se declaran en el `.dpx`: el panel (botón **Resumen**) y `GET /api/<ruta>/summary` funcionan con cualquier modelo (campos guardados y calculados).
- **Copias de seguridad:** `dpx backup` y `dpx run --backup-every`. Ver [DEPLOY](DEPLOY.md) y [QUICKSTART](QUICKSTART.md).

## Límites actuales

No hay tipos `time`/`file`/`image`, ni webhooks/correo integrados, ni exportación directa a PDF (el panel ofrece vista imprimible `@media print`). Ver [ROADMAP](ROADMAP.md) y [GRAMMAR](GRAMMAR.md).
