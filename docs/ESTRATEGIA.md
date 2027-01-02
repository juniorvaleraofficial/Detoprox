# Estrategia, posicionamiento y plan de evolución — Detoprox

**Base analizada:** Detoprox `v1.3.0` · **Fecha:** enero de 2027 · **Propósito:** documento vivo para guiar decisiones de producto, alcance y prioridades a mediano y largo plazo conforme el proyecto madura con uso real.

Este documento complementa a [ROADMAP.md](ROADMAP.md) (estado de hitos) y [VISION_VS_ESTADO.md](VISION_VS_ESTADO.md) (auditoría de la visión maestra).

---

## 1. Posicionamiento frente a alternativas actuales

Detoprox compite en la intersección de tres categorías. La siguiente matriz resume de forma honesta dónde ganan hoy las herramientas maduras y dónde Detoprox `v1.3.0` ofrece una ventaja estructural real:

| Frente a... | Dónde ganan hoy esas alternativas | Dónde gana Detoprox (`v1.3.0`) |
|---|---|---|
| **Backend-as-a-Service ligeros** (PocketBase, Directus, Supabase) | Ecosistema amplio, carga de archivos S3, login social (OAuth), tiempo real y años de validación en producción. | En esas herramientas la lógica suele quedar dispersa entre paneles visuales y políticas SQL (RLS) difíciles de auditar. En Detoprox **todo el sistema —datos, `owner`/`own`, flujos `flow`, topes `max_sum` y `no_overlap`— vive en un único archivo `.dpx` versionable en Git y verificado antes de arrancar**. |
| **Stacks tradicionales y ORMs** (Node/Next + Prisma, Django, Laravel) | Libertad total para implementar cualquier algoritmo, protocolo o integración a medida. | **Cero deuda de dependencias.** Los stacks clásicos arrastran cientos de megabytes en librerías que caducan con frecuencia. Detoprox es **un solo binario nativo C++17** (y 956 KB en WebAssembly) donde base de datos, API REST, panel, Studio, LSP y SDK TypeScript nunca se desincronizan. |
| **No-Code / Low-Code propietarios** (Airtable, Retool, AppSheet, Bubble) | Constructores visuales *drag-and-drop* pulidos y conectores listos para correo, pagos y mensajería. | **Soberanía total y costo 0 USD por usuario.** Sin bloqueo de proveedor, ejecutable offline en una PC de oficina o en un VPS económico (desde ~5 USD/mes) bajo licencia MIT. |

**Diagnóstico honesto en `v1.3.0`:** el núcleo técnico (compilador con diagnósticos y sugerencias, atomicidad transaccional en SQLite, seguridad PBKDF2/sesiones/auditoría, CI en 3 sistemas operativos y módulo WebAssembly idéntico al binario nativo) ya tiene nivel profesional. Lo que separa a Detoprox de ser adoptado masivamente por equipos externos no es falta de sintaxis en el lenguaje, sino **horas de vuelo en producción real, conectores con el exterior y canales oficiales de distribución**.

---

## 2. Tesis estratégica en la era de la IA y disciplina de visión

### Ventaja estructural frente al *vibe coding* tradicional

La mayoría de los asistentes de IA actuales generan **miles de líneas** de frontend, backend y SQL desde cero. Aunque el prototipo inicial parezca rápido, ese código suele ocultar agujeros de permisos, condiciones de carrera y costos altos de mantenimiento a los pocos meses.

Detoprox propone una arquitectura más segura y mantenible:

1. **La IA (o el humano) solo redacta 60–120 líneas declarativas `.dpx`**, auditables de un vistazo en una revisión de cambios.
2. **Un compilador C++17 determinista** valida tipos, referencias, flujos y permisos antes de ejecutar, y garantiza la persistencia transaccional, la propiedad por registro (`owner`/`own`) y la auditoría en tiempo de ejecución.

### Regla anti-dispersión

Tal como se estableció en [VISION_VS_ESTADO.md](VISION_VS_ESTADO.md), el mayor riesgo estratégico de un proyecto ambicioso es intentar lanzar veinte productos a la vez (lenguaje general, nube, educación, mercado laboral, economía/token). Para ganar credibilidad técnica a mediano plazo:

- **Mensaje externo único hoy:** *Detoprox convierte una especificación `.dpx` legible en un sistema de negocio seguro listo para operar (para humanos y agentes de IA).*
- **Separación estricta:** cualquier iniciativa de comunidad ampliada, mercado o tokenomía (`DTPX`) se mantiene fuera del núcleo de código y aplazada hasta cumplir las condiciones de entrada definidas en [VISION_VS_ESTADO.md](VISION_VS_ESTADO.md).

---

## 3. Cinco principios de enfoque a mediano y largo plazo

1. **Posicionar por el problema resuelto, no como «otro lenguaje que aprender».**
   Los equipos dudan antes de adoptar un lenguaje nuevo, pero adoptan rápido una herramienta que les ahorra semanas de código repetitivo y garantiza reglas de negocio desde el primer día. El foco comercial y técnico es ser **infraestructura declarativa de sistemas de negocio**.
2. **Puertas de salida limpias (*Escape Hatches*) en vez de inflar `.dpx`.**
   Evitar convertir `.dpx` en un lenguaje imperativo complejo (sin bucles arbitrarios, llamadas HTTP directas ni motor de plantillas visuales pesadas). Mantener `.dpx` pequeño, puro y verificable, y resolver las necesidades fuera del núcleo mediante dos puentes limpios:
   - **Eventos y webhooks confiables** hacia servicios externos (scripts TypeScript/Python, n8n, correo, mensajería, pasarelas de pago).
   - **Modo *headless* de primera clase** a través del cliente tipado `client.ts` para construir interfaces personalizadas en React, Next.js o aplicaciones móviles.
3. **Obsesionarse con el «Día 2 / Día 300» de producción.**
   Crear un sistema en el Día 1 ya toma segundos. La confianza real de una empresa llega al preguntarse qué ocurre el Día 300: renombrar campos o valores de `enum` con decenas de miles de filas vivas, adjuntar comprobantes PDF/imágenes con respaldo incluido, medir rendimiento y diagnosticar fallos con registros estructurados.
4. **Aprovechar el español como ventaja inicial con escaparate global en inglés.**
   Hay escaso software de sistemas con ergonomía nativa en español (diagnósticos claros, plantillas de facturación/clínica/hotel, guía IA). Consolidar tracción en comunidades, freelancers, universidades y PYMEs hispanohablantes mientras se ofrece documentación espejo en inglés para no cerrar la puerta al ecosistema global de GitHub.
5. **Ritmo `70 / 30` guiado por uso real.**
   A partir de `v1.3.0`, la prioridad no es publicar versiones nuevas en vacío. Al menos el **70%** de cada iteración debe nacer de fricciones observadas operando sistemas reales; el **30%** restante corresponde a la hoja de ruta técnica de base.

---

## 4. Plan de implementación por etapas (`v1.3.0` → `v2.0.0`)

Cada etapa solo se inicia cuando la anterior cumple su criterio de validación o cuando un caso real lo exige.

### Etapa 0 — Validación en fuego real (*Dogfooding* sobre `v1.3.0`)

- **Objetivo:** comprobar que `v1.3.0` resuelve casos reales de principio a fin y detectar fricciones de UX/operación antes de añadir nuevas funciones.
- **Acciones:**
  - Ejecutar las pruebas locales C → A → B en Windows y VS Code (`1.3.0`).
  - Desplegar **2 a 3 proyectos reales** (propios o de clientes/conocidos) en un VPS económico con HTTPS mediante `deploy/docker-compose.yml` + Caddy + `--backup-every 24`.
  - Realizar sesiones de observación sin ayuda con usuarios reales y registrar tiempos, dudas y requisitos faltantes.
- **Criterio de paso:** al menos 2 aplicaciones en uso continuo semanal y lista priorizada de fricciones reales.

### Fase D (`v1.4.0`) — Integración exterior, archivos adjuntos y distribución Docker

- **Webhooks / eventos salientes confiables:**
  - Tabla interna de cola transaccional (*outbox* en SQLite) para no perder eventos aunque el destino externo esté caído.
  - Disparo configurable en operaciones CRUD y transiciones `flow`, con firma `HMAC-SHA256`, cabecera de idempotencia y reintentos con espera exponencial (*backoff*).
- **Archivos adjuntos nativos (`file`):**
  - Nuevo tipo/soporte para subir y descargar PDFs e imágenes con validación estricta de tamaño y tipo MIME, almacenamiento por hash SHA-256 fuera de la raíz web y respeto automático de permisos (`read own`, `delete own`).
  - Integración con `dpx backup` para respaldar base de datos y adjuntos de forma consistente.
- **Publicación oficial de imagen Docker:**
  - Job en `.github/workflows/release.yml` para construir y publicar automáticamente la imagen en `ghcr.io/juniorvaleraofficial/detoprox` en cada Release.

### Fase E (`v1.5.0`) — Operación «Día 2», endurecimiento de seguridad y observabilidad

- **Evolución guiada de esquemas (`dpx migrate`):**
  - Vista previa del plan de cambios (`--dry-run`) antes de tocar bases pobladas, respaldo automático previo y asistencia segura para renombrados y ajustes de valores `enum`.
- **Endurecimiento de seguridad (*fuzzing*):**
  - Pruebas automatizadas con LibFuzzer sobre los tres parsers críticos (`src/dtp.hpp`, `src/json.hpp`, `src/http.hpp`) integradas en CI, junto con límites explícitos frente a conexiones lentas y consumo de memoria.
- **Observabilidad y capacidad medida:**
  - Registros estructurados JSON (`--log-json`), endpoint ligero de métricas/estado y benchmarks públicos reproducibles (lecturas/escrituras por segundo y tamaños recomendados de SQLite WAL).
- **Garantía de compatibilidad `1.x`:** mantener compatibilidad hacia atrás para todo archivo `.dpx` válido de la serie `1.x`.

### Fase F (`v1.6.0`) — Canales oficiales, reportes e internacionalización

- **Registros oficiales (instalación sin pasos manuales):**
  - Extensión publicada en **VS Code Marketplace** y **Open VSX**.
  - Tap oficial de **Homebrew** y envío de manifiestos `packaging/winget/` a `microsoft/winget-pkgs`.
  - Dominio propio para documentación, instaladores y Playground (p. ej. `detoprox.dev`).
- **Bilingüismo de documentación:**
  - `README` y guías principales en espejo inglés/español dentro del sitio estático (`scripts/build_site.py`).
- **Reportes imprimibles / PDF:**
  - Plantillas declarativas de reporte listas para exportar facturas, comprobantes o resúmenes desde la API o el panel.

### Fase G (`v2.0.0`) — Escala multi-servidor opcional (bajo demanda real)

- Mantener **SQLite WAL** como motor predeterminado de cero configuración (cubre PYMEs, herramientas internas y SaaS ligeros/medianos).
- Añadir adaptador **PostgreSQL opcional** (`db "postgres://..."`) únicamente cuando proyectos reales necesiten múltiples réplicas del servidor o alta concurrencia de escritura sostenida.
- Evaluar posibles capacidades futuras (módulos `.dpx`, otros SDKs generados como Python/Go, ecosistema comunitario) solo cuando la adopción activa lo justifique.

---

## 5. Registro de seguimiento

| Etapa | Estado | Disparador / Condición |
|---|---|---|
| **Etapa 0** (Uso real sobre `v1.3.0`) | Pendiente | Inmediata: pruebas locales C → A → B + 2–3 apps reales |
| **Fase D (`v1.4.0`)** | Guardada para implementar | Al recoger hallazgos de la Etapa 0 |
| **Fase E (`v1.5.0`)** | Guardada para implementar | Antes de despliegues críticos de larga duración |
| **Fase F (`v1.6.0`)** | Guardada para implementar | Con estabilidad verificada y usuarios externos |
| **Fase G (`v2.0.0`)** | Aplazada hasta demanda real | Cuando SQLite WAL deje de bastar en producción |
