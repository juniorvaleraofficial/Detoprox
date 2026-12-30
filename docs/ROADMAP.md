# Ruta de Detoprox

## Principio rector
Cada fase se justifica con **uso real**, no con el tamaño de la visión. Regla de paso: antes de abrir una fase nueva, al menos 5 personas distintas deben haber construido algo útil con la anterior (aunque sea pequeño) y haber dicho qué les faltó. Sin eso, se itera la fase actual.

## Qué es Detoprox hoy y su alcance realista
Una herramienta de **especificación a sistema** para prototipos y herramientas internas: modelas datos en un archivo y obtienes backend, panel, docs y cliente. Utilidad real: negocios pequeños, escuelas, clínicas, ONG, hackathons, MVPs, enseñanza de programación, equipos que necesitan un backend en minutos.
Competencia cercana (ser honesto con el usuario): PocketBase, Supabase, Hasura, Prisma, Airtable, Retool/Appsmith. Detoprox **no** les gana en madurez; puede ganar en: (1) lenguaje legible y en español, (2) una sola fuente de verdad que genera todo, (3) que una IA escriba y explique la especificación, (4) crecer más allá de CRUD hacia procesos y documentos.
**No es** (todavía) un backend de producción: tiene usuarios con rol y permisos por modelo, pero sin límite de intentos, caducidad de tokens, auditoría ni TLS propio; una conexión SQLite.

## Fases

| Versión | Tema | Entregables clave | Puerta de salida |
|---|---|---|---|
| **0.5.x** ✅ | Núcleo | `model`, CRUD, validación, panel, docs, OpenAPI, cliente TS, recarga en vivo, CI | `make test` verde en Linux ✔; macOS lo valida el CI al subir el repo |
| **0.6** ✅ | Datos reales | relaciones `ref`, `date`/`datetime`/`enum`, CSV import/export, `dpx check --json`, `.dpx`, gramática EBNF, archivos de comunidad, extensión de VS Code (etapas A–C), workflow de releases | 5 usuarios reales construyen algo (**pendiente**) |
| **0.7** ✅ | Reglas y acceso | expresiones y `check`, campos calculados, token de acceso, extensión de VS Code 0.2.0 (autocompletado, ayuda, vista previa) | 5 usuarios reales construyen algo (**pendiente**) |
| **0.8** ✅ | Flujos y acciones | `flow` (estados y transiciones), acciones `on <estado> set`, panel con botones de transición, extensión de VS Code 0.3.0 | 5 usuarios reales construyen algo (**pendiente**) |
| **0.9** ✅ | Usuarios y reglas | usuarios con rol y su propio token (`dpx users`), permisos por acción y por estado (`access`, `enter`), cerrado por defecto, `unique(a, b)`, `no_overlap` atómico, panel por rol, extensión de VS Code 0.4.0 | un caso real con 2+ roles (**pendiente**) |
| **0.10** ✅ | Uso real | inicio de sesión con contraseña (sesiones que caducan, límite de intentos), resúmenes (totales y agrupación), copias de seguridad manuales y automáticas, `dpx prompt` (guía para IA con ejemplos validados) | lo usa una persona que no programa (**pendiente**) |
| **0.11** | Windows y despliegue | **ejecutable nativo de Windows**, imagen Docker, guía de HTTPS con proxy, filtros por campo en el panel, listados anidados y borrado en cascada | alguien lo instala en Windows sin ayuda |
| **0.12** | IA + Studio | `dpx ask "…"` (la IA escribe el .dpx y lo valida con el parser), **Detoprox Studio** web, servidor de lenguaje (LSP) | un no-programador crea una app sin ayuda |
| **1.0** | Estable | lenguaje versionado con promesa de compatibilidad, Windows nativo, docs completas, guía de despliegue | 3 apps reales en uso continuo |
| **1.x** | Más allá del software | `view`/`report` (documentos y PDF), formularios y procesos, agentes con permisos, reglas para dispositivos (MQTT) | por validar con usuarios |

## Más allá del software (hipótesis, no promesa)
La idea de fondo: **un lenguaje para describir sistemas de cualquier tipo** (un negocio, una clase, un proceso, un dispositivo), del que se generan artefactos distintos. Camino por capas, cada una sobre la anterior:
1. **Datos** (hoy): qué existe.
2. **Reglas y flujos:** qué puede pasar y cuándo (`flow Pedido: nuevo → pagado → enviado`).
3. **Vistas y documentos:** cómo se ve y se imprime (formularios, reportes, PDF, cartas).
4. **Agentes y automatizaciones:** quién actúa (personas, IA, scripts) y con qué permisos.
5. **Físico:** reglas que mueven dispositivos (sensores, alertas) vía protocolos abiertos.
Cada capa debe poder usarse **sola**. Si una capa no consigue usuarios, no se construye la siguiente.

## Lo que NO hacer pronto
Moneda DTPX/blockchain, marketplace, hardware propio, agentes autónomos: dependen de comunidad y confianza que aún no existen. Mantenerlos como visión en `docs/vision/`.

## Riesgos a vigilar
Prometer de más (el repo original ya lo hizo), cambiar la sintaxis demasiado seguido, exponer la API sin autenticación, crecer el alcance antes de pulir la experiencia de los primeros 30 segundos.

## Pistas de apoyo (ver [Visión vs. estado real](VISION_VS_ESTADO.md))
Comunidad y legal (CONTRIBUTING, CODE_OF_CONDUCT, SECURITY, política de marca), distribución (binarios, Docker, Windows), seguridad (fuzzing, modelo de amenazas, binarios firmados) y sostenibilidad (métrica norte, patrocinios) avanzan **en paralelo** al producto desde 0.6. Decisión pendiente: extensión `.dpx` vs `.dpx`.
