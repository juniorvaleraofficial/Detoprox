# Gramática de `.dpx` (v1.2)

Notación EBNF. Esta es la especificación de referencia del lenguaje; el parser (`src/dtp.hpp`) la implementa y `tests/test_core.cpp` la verifica.

```ebnf
archivo     = { declaracion } ;
declaracion = app | db | roles | modelo ;

app         = "app" IDENT ;                        (* como máximo una *)
db          = "db" CADENA ;
roles       = "roles" IDENT { "," IDENT } ;               (* además de admin, que existe siempre *)
modelo      = "model" IDENT "{" { campo | regla | flujo | acceso | unico | solape | maximo } "}" ;   (* al menos un campo *)

campo       = IDENT ":" tipo ( "=" expr | { anotacion } ) ;  (* "=" = campo calculado: int|decimal|text|bool, sin anotaciones *)
regla       = "check" expr [ "message" CADENA ] ;           (* regla del modelo *)

flujo       = "flow" IDENT "{" { transicion | accion | condicion } "}" ; (* IDENT = un campo enum con default *)
transicion  = estado "->" estado { "," estado } ;           (* desde -> destinos permitidos *)
accion      = "on" estado "set" IDENT "=" expr ;            (* asigna un campo al entrar en el estado *)
condicion   = "on" [ estado "->" ] estado "require" expr [ "message" CADENA ] ; (* exige que la condición sea verdadera *)
estado      = IDENT | CADENA ;                              (* un valor del enum *)

acceso      = "access" "{" { permiso } "}" ;
permiso     = ( "read" | "update" | "delete" ) [ "own" ] quien
            | "create" quien
            | "enter" estado quien ;                        (* quién puede pasar a ese estado de un flow *)
quien       = "any" | IDENT { "," IDENT } ;                 (* IDENT = un rol declarado en `roles` (o admin) *)

unico       = "unique" "(" IDENT "," IDENT { "," IDENT } ")" ;   (* combinación única de campos *)
solape      = "no_overlap" IDENT "," IDENT                  (* inicio, fin: rango [inicio, fin) *)
              [ "per" IDENT { "," IDENT } ]                 (* se compara solo dentro del mismo valor de estos campos *)
              [ "ignoring" IDENT estado { "," estado } ]    (* los registros con estos valores no cuentan *)
              [ "message" CADENA ] ;
maximo      = ( "max_count" ENTERO | "max_sum" IDENT "," NUMERO )
              [ "per" IDENT { "," IDENT } ]
              [ "ignoring" IDENT estado { "," estado } ]
              [ "message" CADENA ] ;

tipo        = "int" | "integer"
            | "text" | "string"
            | "decimal" | "float" | "number"
            | "bool" | "boolean"
            | "date" | "datetime"
            | "enum" "(" CADENA { "," CADENA } ")"
            | "ref" IDENT ;                         (* IDENT = nombre de un modelo *)

anotacion   = "required"
            | "unique"
            | "owner"                                       (* solo text; asigna el usuario actual *)
            | "on_delete" ( "restrict" | "cascade" | "set_null" )
            | "default" valor
            | "min" "(" NUMERO ")" | "max" "(" NUMERO ")"
            | "minlen" "(" NUMERO ")" | "maxlen" "(" NUMERO ")"
            | "check" expr [ "message" CADENA ] ;          (* regla del campo *)

valor       = [ "-" ] NUMERO | CADENA | "true" | "false" ;

(* ---- expresiones (de menor a mayor precedencia) ---- *)
expr        = or ;
or          = and { "or" and } ;
and         = not { "and" not } ;
not         = "not" not | cmp ;
cmp         = suma [ ( "==" | "!=" | "<" | "<=" | ">" | ">=" ) suma ] ;
suma        = prod { ( "+" | "-" ) prod } ;
prod        = unario { ( "*" | "/" | "%" ) unario } ;
unario      = "-" unario | primario ;
primario    = NUMERO | CADENA | "true" | "false" | "null"
            | IDENT                                       (* un campo del modelo *)
            | IDENT "(" [ expr { "," expr } ] ")"         (* función *)
            | "(" expr ")" ;

IDENT       = ( letra | "_" ) { letra | digito | "_" } ;   (* ASCII *)
NUMERO      = [ "-" ] digito { digito } [ "." digito { digito } ] ;
CADENA      = '"' { caracter | "\" caracter } '"' ;        (* una sola línea *)
comentario  = ( "#" | "//" ) { cualquiera } fin_de_línea ; (* se ignora *)
```

## Reglas semánticas (las valida el parser)

| Regla | Error |
|---|---|
| `id` no puede declararse (se crea solo) | «'id' se crea automáticamente…» |
| nombres de modelo y de campo únicos | «ya existe» / «está repetido» |
| dos modelos no pueden generar la misma ruta | «generarían la misma ruta» |
| `min`/`max` solo en `int` y `decimal`; `minlen`/`maxlen` solo en `text` | «solo aplica a …» |
| `min` ≤ `max`, `minlen` ≤ `maxlen` | «min es mayor que max» |
| el `default` debe tener el tipo del campo (`int` entero, `date` válida, `enum` uno de sus valores…) | «el default de 'x' debe ser …» |
| `ref` no admite `default` | «no admite default» |
| `ref` debe apuntar a un modelo declarado (en cualquier posición del archivo) | «el modelo 'X' … no existe. ¿quisiste decir…?» |
| los valores de un `enum` no se repiten ni pueden estar vacíos | «repetido» / «no puede estar vacío» |
| un `flow` necesita un campo `enum` con `default` (el estado inicial) y como máximo un flujo por campo | «necesita un campo enum» / «necesita un default» / «ya tiene un flujo» |
| los estados de un `flow` deben ser valores del enum | «no es un valor de 'x'. ¿quisiste decir…?» |
| cada estado define sus destinos una sola vez, sin repetirlos ni apuntar a sí mismo | «ya definiste las transiciones…» / «a sí mismo» / «repetido» |
| `on estado set campo = expr`: el campo debe existir, no ser calculado ni el propio campo de estado, y la expresión debe tener su tipo | «da número pero el campo es date» |
| `on [desde ->] estado require cond`: la condición debe dar `bool` y, si indica `desde -> estado`, la transición debe existir | «debe dar verdadero/falso» / «la transición … no existe» |
| `owner`: solo en `text`, máximo uno por modelo, incompatible con `default` | «solo aplica a campos 'text'» / «ya tiene un campo 'owner'» / «no puede combinarse» |
| `read\|update\|delete own`: requiere un campo `owner`; `create own` y `admin` en `own` se rechazan; no repetir rol ya con acceso total | «necesita que el modelo … declare un campo 'text owner'» / «solo aplica a read, update o delete» |
| cada rol usado en `access` debe estar declarado en `roles` (o ser `admin` / `any`); `any` no se combina con otros | «el rol 'x' no está declarado… ¿quisiste decir…?» / «'any' ya incluye a todos» |
| `roles` no puede repetir nombres ni declarar `admin` o `any` | «repetido» / «'admin' ya existe siempre» |
| `enter` necesita un `flow` y el estado debe pertenecer a alguno | «'enter' necesita un flujo» / «no pertenece a ningún flujo» |
| `unique(...)` necesita dos o más campos guardados (no calculados), sin repetir | «al menos dos campos» / «campo calculado» / «repetido» |
| `no_overlap`: inicio y fin son campos guardados, distintos y del mismo tipo (`date`, `datetime`, `int` o `decimal`); `per` agrupa por otros campos | «campos de rango» / «del mismo tipo» / «ya es parte del rango» |
| `max_count N` (`N ≥ 1` entero) / `max_sum campo, N` (`N > 0`, campo guardado `int`/`decimal`); `per` sin repetidos ni el propio campo sumado | «necesita un entero ≥ 1» / «debe ser mayor que 0» / «necesita un campo numérico» |
| `ignoring`: el campo es `enum` o `text`; en un `enum`, los valores deben pertenecerle | «necesita un campo enum o text» / «no es un valor de…» |
| los nombres de modelo no pueden empezar por `_dpx` (uso interno) | «reservados para uso interno» |
| los campos de una expresión deben existir en el modelo; en un campo calculado, estar declarados **antes** | «el campo 'x' no existe… ¿quisiste decir…?» / «se declara después» |
| `child_count(Hijo[, ref])` / `child_sum(Hijo, campo[, ref])`: `Hijo` debe existir, `ref` debe apuntar al modelo actual (único si se omite), `campo` numérico guardado | «no tiene ningún campo 'ref …'» / «tiene varias referencias» / «necesita un campo numérico» |
| las expresiones se comprueban por tipos (número, texto, verdadero/falso) | «no se puede comparar número con texto», «'+' necesita dos números o dos textos»… |
| una regla `check` debe dar verdadero/falso; un calculado, el tipo de su campo | «una regla 'check' debe dar verdadero/falso», «la expresión de 'x' da texto pero el campo es decimal» |
| funciones: nombre y número de argumentos válidos | «función desconocida 'x'», «'round' espera 1 o 2 argumento(s)» |
| `on_delete restrict \| cascade \| set_null`: solo aplica a `ref` y `set_null` no se combina con `required` | «solo aplica a campos 'ref'» / «no puede combinarse» |
| `and`, `or`, `not`, `true`, `false`, `null` no pueden ser nombres de campo | «es una palabra reservada» |

## Funciones integradas

`len(s)`, `lower(s)`, `upper(s)`, `trim(s)`, `contains(s, sub)`, `startswith(s, p)`, `endswith(s, suf)`, `abs(x)`, `round(x[, dec])`, `min(a, b)`, `max(a, b)`, `if(cond, a, b)`, `coalesce(val, respaldo)`, `today()`, `now()`, `days_between(f1, f2)`, `child_count(Hijo[, ref])`, `child_sum(Hijo, campo[, ref])`.

## Formatos

- **`date`**: `AAAA-MM-DD` con mes, día y años bisiestos comprobados.
- **`datetime`**: `AAAA-MM-DDTHH:MM[:SS[.fff]][Z|±HH:MM]` (ISO 8601; separador `T` obligatorio).
- **Ruta de un modelo**: plural español en minúsculas (vocal → `+s`, consonante → `+es`, `z` → `ces`, ya en `s` → igual).

## Compatibilidad

A partir de Detoprox `1.0.0`, la gramática sigue versionado semántico con compatibilidad retroactiva dentro de la rama `1.x`. Cualquier cambio se registra en el [CHANGELOG](../CHANGELOG.md).
