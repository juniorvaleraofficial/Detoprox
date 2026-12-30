# Visión estratégica vs. estado real

**Versión analizada:** 0.10.0 (actualizado desde la 0.5.1; revisado en la 0.10.0) · **Fecha:** diciembre de 2026
**Base:** documento «Visión estratégica, propósito y hoja de ruta maestra» (secciones 1 a 21; el texto recibido se cortó al empezar la sección 22, *Detoprox Cloud*).

Leyenda: **Hecho** = existe y está probado · **Parcial** = existe una parte · **Pendiente** = sin iniciar · **Aplazado** = decisión deliberada de no construirlo aún.

## Resumen

Hoy existe el **núcleo de un solo pilar**: «de una descripción a un sistema que corre» (secciones 4, 5, 7 y 11 en parte). El resto de la visión (IA, automatización, comunidad, proyectos, mercado, economía, cadena de bloques) está **sin iniciar**, y eso es correcto: la propia visión dice que cada componente debe aportar valor por sí mismo antes de que exista el ecosistema completo. Lo que falta no es tamaño de visión sino **base**: usuarios reales, gobernanza abierta, seguridad y distribución.

## Matriz

| § | Pilar | Estado | Qué hay hoy | Qué falta / siguiente paso |
|---|---|---|---|---|
| 1 | Identidad | Parcial | Nombre, lema y repositorio; README y assets coherentes; **extensión `.dpx` decidida en la 0.6** | Política de marca |
| 2 | Ciclo completo de creación (11 pasos) | Parcial | Cubre el paso 5 (desarrollar) y parte del 8 (publicar, solo en local) | Pasos 1–4, 6, 7, 9–11 (ver §9, §15, §16, §17) |
| 3 | Principios | Parcial | Modular, útil por sí solo, seguridad por diseño, sin dependencias de proveedor | «Contribuciones verificables», privacidad y transparencia formalizadas (SECURITY, gobernanza) |
| 4 | Lenguaje | Parcial | Lenguaje **declarativo** con **expresiones tipadas**: `app`, `db`, `model`, 8 tipos, `check`, campos calculados, 11 funciones, gramática EBNF | Funciones definidas por el usuario, módulos, tipos propios, condicionales y bucles como sentencias, reglas entre registros. Hoy **no es un lenguaje de propósito general** |
| 5 | Compilador y runtime | Parcial | Léxico, sintaxis, AST, validación semántica, diagnósticos con línea/columna y sugerencias, pruebas automatizadas | Ejecución de programas, sistema de tipos más rico, gestión de dependencias, depuración, optimización, portabilidad (Windows nativo) |
| 6 | Biblioteca estándar | Pendiente | JSON, HTTP y SQLite existen **internamente** en C++, no expuestos al lenguaje | Definir qué se expone y cuándo (después de tener expresiones) |
| 7 | Detoprox Web | Parcial | REST, CRUD, validación y reglas (incluidas las que miran otros registros), relaciones, CSV, **resúmenes**, **usuarios con rol, contraseña y sesiones que caducan**, permisos por acción y por estado, **copias de seguridad**, docs automáticas (OpenAPI), cliente TypeScript, panel generado que se adapta al rol, recarga en vivo | TLS, auditoría, permisos por registro, filtros por campo y listados anidados, despliegue (Docker/HTTPS), otros clientes (Python/Go), frontend generado más allá del panel, **Windows nativo** |
| 8 | Hexa-Use | Parcial | Separación real en dominio (AST), aplicación (`service`), adaptadores (`http`, `db`) y UI (`web`) | Especificación escrita, plantillas, `dpx` que valide la estructura, ejemplos fuera de Detoprox, archivo de configuración |
| 9 | Detoprox AI | Parcial | **`dpx prompt`**: guía para que cualquier IA escriba el `.dpx` (sus ejemplos se validan en las pruebas), más la skill de desarrollo del proyecto | `dpx ask` integrado con aprobación humana, permisos y registro de lo que la IA hizo, modelos locales y externos, agentes |
| 10 | Automations | Parcial | **Flujos de estado** con transiciones controladas y **acciones automáticas** al entrar en un estado (`on … set`) | Eventos y disparadores, tareas programadas, integración con APIs externas, procesos de larga duración, intervención humana y registro de actividad |
| 11 | Tools / IDE | Parcial | CLI `dpx` (`run`, `check [--json]`, `new`, `openapi`, `ts`, `token`, `users`, `backup`, `prompt`), 7 plantillas, CI, **extensión de VS Code 0.4.0** (resaltado, errores en vivo, autocompletado, ayuda, vista previa; sin probar en un VS Code real) | LSP completo, gestor de paquetes, depuración, despliegue; Studio |
| 12 | Labs | Pendiente | — | Carpeta `labs/` y proceso de propuestas (RFC) que proteja el núcleo |
| 13 | Learn | Pendiente | Guía rápida y 3 plantillas | Tutoriales guiados por proyecto, retos, ejercicios |
| 14 | Community | Parcial | Repo público, licencia MIT, `CONTRIBUTING`, `CODE_OF_CONDUCT`, `SECURITY`, plantillas de issues y de PR | Activar Discussions, `GOVERNANCE`, primeros usuarios externos |
| 15 | Projects | Pendiente | — | Aplazado hasta que haya comunidad activa |
| 16 | Market / WorkChain | Aplazado | — | Aplazado hasta tener usuarios y contribuciones reales |
| 17–20 | DTPX / PRAXIS / Chain / modelo económico | Aplazado | Solo conceptos | Ver «Condiciones de entrada» |
| 21 | Legal | Parcial | Licencia MIT, `SECURITY.md`, declaración tipo DCO en `CONTRIBUTING` | Política de marca «Detoprox», privacidad, términos. **Requiere asesoría legal**; esto no es asesoría legal |
| 22 | Cloud | Sin datos | (texto cortado) | Pegar el resto del documento |

## Decisiones que conviene tomar ya

1. ~~Extensión de archivo~~ **Resuelta en la 0.6:** `.dpx` es la oficial; `.dtp` se acepta como alias en desuso.
2. **Qué significa «lenguaje propio».** Un lenguaje de propósito general que compita con C, Go o Python no es alcanzable a corto plazo. La ruta realista es un **lenguaje que crece desde dentro**: primero declarativo (hoy), luego expresiones y validaciones (`check precio > 0`), campos calculados, reglas (`on create …`), funciones y módulos, ejecutados por un intérprete embebido antes de pensar en un compilador. Cada paso es útil por sí mismo y conserva lo anterior.
3. **Producto vs. ecosistema.** Comunicar hoy una sola cosa: *Detoprox, de una descripción a un sistema que corre*. El ecosistema (Learn, Projects, Market, DTPX) se presenta como visión, no como oferta.
4. **Qué se queda fuera del repositorio de código.** DTPX, tokenomía y blockchain no deben mezclarse con el núcleo: documentos conceptuales aparte (`docs/vision/`) y, si llegan a existir, repositorios separados.

## Lo que falta y no estaba en la visión

**Producto**
- ~~Especificación formal (EBNF)~~ hecha en `docs/GRAMMAR.md`; falta el **versionado con promesa de compatibilidad** (1.0).
- **Palabras clave bilingües** (`model`/`modelo`, `required`/`obligatorio`): coherente con «accesible» y con tu comunidad hispanohablante.
- **Playground en el navegador** (parser compilado a WebAssembly): probar Detoprox sin instalar nada es la mayor palanca de adopción.
- Respaldo, exportación e importación de datos; migraciones más allá de «solo añadir columnas».
- Registro estructurado (logs) y métricas básicas.

**Seguridad**
- Modelo de amenazas escrito, `SECURITY.md` y canal para reportar vulnerabilidades.
- *Fuzzing* del parser y del servidor HTTP.
- Cadena de suministro: binarios firmados, lista de dependencias (SBOM), versiones fijadas.
- Para la IA: lista de permisos, registro de acciones, aprobación humana previa a aplicar cambios.

**Distribución**
- Releases con binarios (Linux, macOS, Windows), imagen Docker, instalación con un comando (Homebrew, winget).
- Sitio de documentación (GitHub Pages).

**Comunidad y sostenibilidad**
- ~~Archivos de comunidad~~ hechos en la 0.6; falta la política de marca.
- **Métrica norte:** «tiempo hasta la primera app funcionando» y «apps reales en uso». Sin medirlo, la hoja de ruta se guía por intuición.
- **Modelo de sostenibilidad sin token:** patrocinios, soporte, alojamiento de pago. Responde a «¿quién paga el mantenimiento?» antes de DTPX.
- Entrevistas con usuarios reales (la regla de los 5 usuarios de la hoja de ruta).

## Verificación sin cadena de bloques (adelanto de §17–18)

«Proof of Contribution» puede empezar **sin token ni blockchain**: commits firmados, historial de Git, `CHANGELOG` con créditos, revisiones de PR y reconocimiento público. Es verificable, gratuito y enseña qué contribuciones valoran de verdad los participantes antes de diseñar incentivos económicos.

## Condiciones de entrada para DTPX (propuesta)

No emitir ni diseñar ningún token hasta cumplir **todas**:
1. Producto en uso real continuo (apps de terceros funcionando).
2. Comunidad que contribuye sin incentivo económico.
3. Verificación de contribuciones funcionando sin cadena de bloques.
4. Dictamen legal y regulatorio por jurisdicción (la emisión de tokens puede estar regulada).
5. Simulación económica y auditoría de seguridad independientes.
6. Un problema concreto que la cadena resuelva y que no se resuelva ya con Git, firmas y una base de datos.

Las cifras de distribución del documento (35 % / 25 % / 10 %…) quedan como **hipótesis históricas**, tal como indica la propia visión.

## Ruta integrada

Cinco pistas paralelas; el producto manda y las demás lo sostienen.

| Pista | 0.6 | 0.7 | 0.8 | 0.9 | 1.0 |
|---|---|---|---|---|---|
| **Producto / lenguaje** | ✅ relaciones, `date`, `enum`, `.dpx`, EBNF | ✅ expresiones, `check`, calculados, token | ✅ flujos y acciones | funciones, intérprete | lenguaje versionado |
| **Herramientas** | ✅ `check --json`, ✅ VS Code A–C; binarios (workflow listo, sin probar) | ✅ autocompletado, ayuda y vista previa en VS Code (sin probar en el editor) | LSP | playground WASM, Studio | Windows nativo |
| **IA** | — | — | permisos y registro | `dpx ask` con aprobación | agentes acotados |
| **Comunidad y legal** | ✅ CONTRIBUTING, CoC, SECURITY; marca pendiente | Discussions, primeros 5 usuarios | gobernanza simple | Labs + RFC | docs completas |
| **Sostenibilidad** | métrica norte | patrocinios | soporte | alojamiento (Cloud) | decidir sobre DTPX con las condiciones de arriba |

Detalle de fases en [ROADMAP](ROADMAP.md) y de herramientas en [VS Code y Studio](VSCODE_Y_STUDIO.md).
