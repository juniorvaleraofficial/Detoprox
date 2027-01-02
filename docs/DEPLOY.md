# Despliegue en producción

Detoprox sirve HTTP plano y almacena los datos en SQLite. Para exponerlo de forma segura en Internet o en una red de oficina:

1. Ponlo detrás de un **proxy inverso con HTTPS** (Caddy o Nginx).
2. Configura **autenticación** (roles + usuarios con contraseña, o `DPX_TOKEN`).
3. Activa **copias de seguridad automáticas** (`--backup-every 24 --backup-keep 14`).
4. Usa `--trust-proxy` únicamente cuando el proxy inverso reescriba `X-Forwarded-For` / `X-Real-IP`.
5. Si no quieres exponer el esquema público (`/_schema`, `/openapi.json`, `/client.ts`), añade `--private-schema`.

## Opción 1: Docker Compose + Caddy (HTTPS automático)

```bash
mkdir -p deploy/data
cp examples/hotel.dpx deploy/data/app.dpx
# Edita deploy/Caddyfile con tu dominio real
cd deploy
docker compose up -d --build
```

Para crear usuarios dentro del contenedor:

```bash
docker compose exec detoprox dpx users add admin /data/app.dpx --role admin --password
docker compose exec detoprox dpx users add ana /data/app.dpx --role recepcion --password
```

## Opción 2: Binario en Linux con systemd + Nginx

1. Instala el binario: `sudo make install` (queda en `/usr/local/bin/dpx`).
2. Crea el usuario y directorio de datos:
   ```bash
   sudo useradd -r -m -d /var/lib/detoprox -s /usr/sbin/nologin detoprox
   sudo cp examples/hotel.dpx /var/lib/detoprox/app.dpx
   sudo chown -R detoprox:detoprox /var/lib/detoprox
   ```
3. Copia `deploy/detoprox.service` a `/etc/systemd/system/detoprox.service` y activa el servicio:
   ```bash
   sudo systemctl daemon-reload
   sudo systemctl enable --now detoprox
   sudo systemctl status detoprox
   ```
4. Configura Nginx usando `deploy/nginx.conf` (ajusta `server_name` y rutas SSL).

## Opción 3: Instaladores de 1 comando, Homebrew, winget y Windows nativo

**Linux / macOS (1 comando, con verificación SHA-256):**

```bash
curl -fsSL https://juniorvaleraofficial.github.io/Detoprox/install.sh | sh
```

**Windows (PowerShell, con verificación SHA-256 y copia automática de DLLs UCRT64):**

```powershell
irm https://juniorvaleraofficial.github.io/Detoprox/install.ps1 | iex
```

**Homebrew / winget:** cada Release adjunta `detoprox.rb` y los 4 manifiestos YAML de winget (`JuniorValera.Detoprox*.yaml`), también mantenidos en `packaging/`.

**Compilación manual en Windows nativo (MSYS2 «UCRT64»):**

Descarga `dpx-v1.3.0-Windows-x86_64.zip` desde Releases o compila con MSYS2:

```bash
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sqlite3
g++ -std=c++17 -O2 -Wall -Wextra -pthread src/main.cpp -o build/dpx.exe -lsqlite3 -lws2_32 -lbcrypt -static-libgcc -static-libstdc++
```

Ejecuta `dpx.exe run mi_app.dpx --backup-every 24`.

## Copias de seguridad y restauración

- Manual (segura en caliente): `dpx backup /data/app.dpx --keep 14`
- Verificación: `dpx backup --check backups/app-YYYYMMDD-HHMMSS.db`
- Restauración: detén el servicio, guarda la base actual aparte, copia el archivo `.db` verificado sobre la ruta original y arranca de nuevo.

## Variables de entorno útiles

| Variable | Equivalente | Descripción |
|---|---|---|
| `DPX_TOKEN` | `--token` | Token maestro (admin); mínimo 16 caracteres |
| `DPX_CORS` | `--cors` | Origen CORS permitido (por defecto `*`) |
| `DPX_TRUST_PROXY` | `--trust-proxy` | `1` para leer IP real desde `X-Forwarded-For` / `X-Real-IP` |
| `DPX_PRIVATE_SCHEMA` | `--private-schema` | `1` para proteger `/_schema`, `/openapi.json` y `/client.ts` |
| `DPX_AI_KEY` | — | Clave de API OpenAI-compatible para `dpx ask` y Studio IA |
| `DPX_AI_URL` | — | URL del endpoint OpenAI-compatible (opcional) |
| `DPX_AI_MODEL` | — | Modelo de IA (opcional, por defecto `gpt-4o-mini`) |
