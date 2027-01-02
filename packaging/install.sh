#!/bin/sh
# Instalador oficial de Detoprox para Linux y macOS.
# Uso:
#   curl -fsSL https://juniorvaleraofficial.github.io/Detoprox/install.sh | sh
#   curl -fsSL https://juniorvaleraofficial.github.io/Detoprox/install.sh | sh -s -- --with-vscode
#
# Variables opcionales:
#   DPX_VERSION=1.3.0          (por defecto: latest)
#   DPX_INSTALL_DIR=~/.local/bin
#   DPX_RELEASE_BASE_URL=...   (útil para mirrors o pruebas offline)
set -eu

REPO="juniorvaleraofficial/Detoprox"
VERSION="${DPX_VERSION:-latest}"
WITH_VSCODE=0

for arg in "$@"; do
  case "$arg" in
    --with-vscode) WITH_VSCODE=1 ;;
    -h|--help)
      echo "Uso: install.sh [--with-vscode]"
      echo "Variables: DPX_VERSION, DPX_INSTALL_DIR, DPX_RELEASE_BASE_URL"
      exit 0
      ;;
    *)
      echo "error: opción desconocida: $arg" >&2
      exit 2
      ;;
  esac
done

OS="$(uname -s)"
ARCH="$(uname -m)"
case "$OS" in
  Linux) OS_TAG="Linux" ;;
  Darwin) OS_TAG="macOS" ;;
  *)
    echo "error: sistema operativo no soportado por install.sh: $OS (en Windows usa install.ps1)." >&2
    exit 1
    ;;
esac

case "$ARCH" in
  x86_64|amd64) ARCH_TAG="x86_64" ;;
  arm64|aarch64) ARCH_TAG="arm64" ;;
  *)
    echo "error: arquitectura no soportada: $ARCH" >&2
    exit 1
    ;;
esac

# Resolver versión si es "latest" y no se fijó URL base
if [ "$VERSION" = "latest" ]; then
  if [ -n "${DPX_RELEASE_BASE_URL:-}" ]; then
    echo "error: especifica DPX_VERSION cuando uses DPX_RELEASE_BASE_URL." >&2
    exit 2
  fi
  TAG="$(curl -fsSL "https://api.github.com/repos/$REPO/releases/latest" | sed -n 's/.*"tag_name"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' | head -n 1)"
  if [ -z "$TAG" ]; then
    echo "error: no se pudo resolver la última versión de $REPO." >&2
    exit 1
  fi
  VERSION="${TAG#v}"
else
  VERSION="${VERSION#v}"
  TAG="v$VERSION"
fi

BASE_URL="${DPX_RELEASE_BASE_URL:-https://github.com/$REPO/releases/download/$TAG}"
BASE_URL="${BASE_URL%/}"
ARCHIVE="dpx-${TAG}-${OS_TAG}-${ARCH_TAG}.tar.gz"
SHA_FILE="${ARCHIVE}.sha256"

# Elegir destino de instalación
if [ -n "${DPX_INSTALL_DIR:-}" ]; then
  INSTALL_DIR="$DPX_INSTALL_DIR"
elif [ -w "/usr/local/bin" ]; then
  INSTALL_DIR="/usr/local/bin"
else
  INSTALL_DIR="$HOME/.local/bin"
fi

sha256_of() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | awk '{print $1}'
  elif command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | awk '{print $1}'
  else
    echo "error: se requiere sha256sum o shasum para verificar la integridad." >&2
    exit 1
  fi
}

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

echo "Descargando $ARCHIVE ($TAG)..."
curl -fsSL "$BASE_URL/$ARCHIVE" -o "$TMP/$ARCHIVE"
curl -fsSL "$BASE_URL/$SHA_FILE" -o "$TMP/$SHA_FILE"

EXPECTED="$(awk '{print $1}' "$TMP/$SHA_FILE" | head -n 1 | tr '[:upper:]' '[:lower:]')"
ACTUAL="$(sha256_of "$TMP/$ARCHIVE" | tr '[:upper:]' '[:lower:]')"
if [ -z "$EXPECTED" ] || [ "$EXPECTED" != "$ACTUAL" ]; then
  echo "error: verificación SHA-256 fallida para $ARCHIVE" >&2
  echo "  esperado: $EXPECTED" >&2
  echo "  obtenido: $ACTUAL" >&2
  exit 1
fi
echo "SHA-256 verificado."

tar -xzf "$TMP/$ARCHIVE" -C "$TMP"
BIN_PATH="$TMP/dpx-${TAG}-${OS_TAG}-${ARCH_TAG}/dpx"
if [ ! -f "$BIN_PATH" ]; then
  echo "error: el archivo descargado no contiene el binario esperado ($BIN_PATH)." >&2
  exit 1
fi

mkdir -p "$INSTALL_DIR"
install -m 755 "$BIN_PATH" "$INSTALL_DIR/dpx"
echo "Detoprox instalado en $INSTALL_DIR/dpx"

if [ "$WITH_VSCODE" -eq 1 ]; then
  VSIX="detoprox-${VERSION}.vsix"
  echo "Descargando extensión de VS Code ($VSIX)..."
  curl -fsSL "$BASE_URL/$VSIX" -o "$TMP/$VSIX"
  curl -fsSL "$BASE_URL/${VSIX}.sha256" -o "$TMP/${VSIX}.sha256"
  EXP_V="$(awk '{print $1}' "$TMP/${VSIX}.sha256" | head -n 1 | tr '[:upper:]' '[:lower:]')"
  ACT_V="$(sha256_of "$TMP/$VSIX" | tr '[:upper:]' '[:lower:]')"
  if [ -z "$EXP_V" ] || [ "$EXP_V" != "$ACT_V" ]; then
    echo "error: verificación SHA-256 fallida para $VSIX" >&2
    exit 1
  fi
  if command -v code >/dev/null 2>&1; then
    code --install-extension "$TMP/$VSIX"
  else
    echo "aviso: no se encontró el comando 'code'. Guarda $VSIX o instálalo manualmente." >&2
  fi
fi

"$INSTALL_DIR/dpx" version
case ":$PATH:" in
  *":$INSTALL_DIR:"*) ;;
  *) echo "aviso: añade $INSTALL_DIR a tu PATH para ejecutar 'dpx' directamente." ;;
esac
