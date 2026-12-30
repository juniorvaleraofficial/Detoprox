# Guía rápida

## 1. Requisitos

- Compilador C++17 (`g++` o `clang++`)
- SQLite con cabeceras: `sudo apt install libsqlite3-dev` (Debian/Ubuntu) · macOS ya lo incluye
- Linux o macOS (en Windows, WSL)

## 2. Compilar y probar

```bash
make          # genera build/dpx
make test     # opcional; necesita python3
```

## 3. Tu primera app

```bash
./build/dpx new tareas mis_tareas.dpx
./build/dpx run mis_tareas.dpx --open
```

Se abre el panel en <http://localhost:3000>. Prueba:

- **+ Nuevo** para crear una tarea (la validación del `.dpx` se aplica en el formulario).
- Clic en un encabezado para ordenar; escribe en el buscador para filtrar.
- `/docs` para probar la API; `/client.ts` para descargar el cliente TypeScript.

## 4. Edítalo en vivo

Con el servidor corriendo, abre `mis_tareas.dpx` y añade un campo:

```
model Tarea {
  titulo: text required
  fecha:  text
  ...
}
```

Guarda. El panel se actualiza solo y la base de datos recibe la columna nueva **sin perder datos**. Si te equivocas, verás el error con línea y columna en una barra roja y la app sigue funcionando con la última versión válida.

## 5. Usarlo desde otra app

```bash
./build/dpx ts mis_tareas.dpx -o client.ts
```

```ts
import { DetoproxClient } from "./client";
const api = new DetoproxClient("http://localhost:3000");
const t = await api.tareas.create({ titulo: "Probar Detoprox" });
const pagina = await api.tareas.list({ search: "probar", order: "-id" });
```

El cliente usa `fetch` (navegadores y Node 18+). Con `CORS` abierto por defecto, funciona desde un servidor de desarrollo como Vite.

## 6. Relaciones y más

```bash
./build/dpx new tienda mi_tienda.dpx
./build/dpx run mi_tienda.dpx --open
```

La plantilla `tienda` usa `ref` (los pedidos apuntan a clientes y productos), `enum` y fechas; en el panel verás selectores con nombres y podrás **Exportar CSV** e **Importar CSV**.

## 7. Reglas y campos calculados

```bash
./build/dpx new reservas mis_reservas.dpx
./build/dpx run mis_reservas.dpx --open
```

La plantilla `reservas` valida que `fin > inicio` y calcula `subtotal`, `total` y `vip`. Prueba a guardar una reserva con la salida antes de la entrada: verás el mensaje de la regla bajo el campo.

## 8. Flujos de estado

```bash
./build/dpx new pedidos mis_pedidos.dpx
./build/dpx run mis_pedidos.dpx --open
```

En la plantilla `pedidos`, cada pedido solo puede avanzar por las transiciones declaradas (`nuevo → pagado → enviado → entregado`, o `cancelado`). El panel muestra en cada fila **botones de transición** (`→ pagado`) y, al entrar en un estado, las fechas se rellenan solas (`on pagado set pagado_en = today()`). Prueba a saltar un paso desde la API y verás el mensaje con las opciones válidas.

## 9. Usuarios, roles y permisos

```bash
./build/dpx new hotel mi_hotel.dpx
./build/dpx users add ana mi_hotel.dpx --role recepcion     # muestra su token UNA vez: guárdalo
./build/dpx users add gus mi_hotel.dpx --role gerente
./build/dpx run mi_hotel.dpx --open
```

El panel te pedirá el token: entra primero como `ana` y verás que **no** puede borrar ni cancelar reservas; luego como `gus` (gerente), que puede todo. La plantilla `hotel` también impide reservar una habitación ya ocupada (los rangos que se solapan) y repetir una tarea de limpieza el mismo día. Si el archivo declara `roles` y todavía no has creado ningún usuario, la API rechaza todo: es a propósito.

## 10. Entrar con usuario y contraseña

Los tokens largos son para programas. Las personas entran con usuario y contraseña:

```bash
./build/dpx users add ana mi_hotel.dpx --role recepcion
./build/dpx users passwd ana mi_hotel.dpx        # te pide la contraseña (mínimo 10 caracteres) sin mostrarla
./build/dpx run mi_hotel.dpx --open
```

El panel muestra un formulario de **usuario y contraseña**; la sesión dura 12 horas (`--session-hours 8` la cambia) y *Salir* la cierra. Tras varios intentos fallidos el acceso se bloquea unos segundos.

## 11. Totales y copias de seguridad

- **Resumen:** en el panel, botón **Resumen**: elige agrupar por un campo (estado, mes, cliente…) y qué calcular (número de registros, suma o promedio de un campo). Por API: `GET /api/pedidos/summary?group=estado&sum=total`.
- **Copia de seguridad ahora:** `./build/dpx backup mi_app.dpx` (se puede hacer con el servidor funcionando; la guarda en `backups/` y la verifica).
- **Copias automáticas:** `./build/dpx run mi_app.dpx --backup-every 24 --backup-keep 14` (una al arrancar y una cada 24 h, conservando las 14 últimas).
- **Restaurar:** detén el servidor, guarda la base actual aparte y copia la copia sobre ella (`cp backups/mi_app-AAAAMMDD-HHMMSS.db mi_app.db`).

## 12. Pedirle el `.dpx` a una IA

```bash
./build/dpx prompt > guia.md
```

Pega el contenido de `guia.md` en ChatGPT, Claude u otra IA y, a continuación, describe tu negocio con tus palabras. Te devolverá un archivo `.dpx`; guárdalo y compruébalo con `./build/dpx check mi_app.dpx`. Si da error, pégale el mensaje a la IA: trae la línea, la columna y a veces la corrección.

## 13. Solo un token (sin roles)

```bash
export DPX_TOKEN=$(./build/dpx token)     # en Linux, macOS o dentro de WSL
./build/dpx run mi_app.dpx
```

El panel te pedirá el token. Desde código: `Authorization: Bearer <token>`. Más en [SECURITY](../SECURITY.md).

## 14. Editor

Instala la extensión de [`editors/vscode`](../editors/vscode/README.md) para resaltado y errores en vivo.

## Problemas comunes

| Síntoma | Solución |
|---|---|
| `sqlite3.h: No such file` | instala `libsqlite3-dev` |
| `no se pudo usar el puerto 3000` | `--port 3001` |
| Quiero otra base de datos | `--db ruta.db` o `db "ruta.db"` en el `.dpx` |
