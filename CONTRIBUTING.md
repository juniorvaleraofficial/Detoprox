# Cómo contribuir a Detoprox

¡Gracias por querer ayudar! Detoprox es pequeño a propósito: cada cambio debe poder entenderse y probarse.

## Antes de empezar

- Para algo grande (un tipo nuevo, un cambio de sintaxis), abre primero un *issue* o una *discusión* para acordar el enfoque.
- Para errores y mejoras pequeñas, puedes ir directo al Pull Request.

## Preparar el entorno

```bash
# Necesitas g++ o clang++ (C++17), libsqlite3-dev, python3 y (opcional) node
make          # compila build/dpx
make test     # pruebas unitarias + extremo a extremo + extensión de VS Code
```

## Reglas del proyecto

1. **Todo cambio lleva pruebas**: una unitaria por regla del parser (con línea y columna del error) y una de extremo a extremo por comportamiento HTTP, incluyendo entradas hostiles.
2. **La documentación solo afirma lo verificado.** Si algo no se pudo probar, dilo (ver `docs/ESTADO.md`).
3. **Seguridad por diseño:** SQL siempre parametrizado, listas blancas para nombres de campo, límites de tamaño y de tiempo. Nada de exponer errores internos al cliente.
4. **El AST es la única fuente de verdad:** API, base de datos, OpenAPI, cliente y panel se derivan de él.
5. **Cambios de sintaxis:** actualiza `docs/GRAMMAR.md`, `docs/LANGUAGE.md` y el `CHANGELOG`, y evita romper archivos existentes.
6. **Commits firmados y con mensaje claro** (por ejemplo `feat:`, `fix:`, `docs:`). Firmar commits ayuda a verificar quién contribuyó.

## Flujo

1. Haz un *fork* y crea una rama (`feat/mi-cambio`).
2. Escribe el código **y** las pruebas; ejecuta `make test`.
3. Actualiza documentación y `CHANGELOG.md`.
4. Abre el Pull Request describiendo qué cambia y cómo lo probaste.

## Licencia

Al contribuir aceptas que tu aportación se publique bajo la licencia MIT del proyecto (ver `LICENSE`). Certificas que tienes derecho a aportar ese código (equivale al *Developer Certificate of Origin*, https://developercertificate.org).
