#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT_DIR="$ROOT/build/wasm"
mkdir -p "$OUT_DIR"

if command -v em++ >/dev/null 2>&1; then
  EMXX="$(command -v em++)"
elif [ -x "/tmp/emsdk/upstream/emscripten/em++" ]; then
  EMXX="/tmp/emsdk/upstream/emscripten/em++"
else
  echo "error: no se encontró em++. Instala Emscripten (emsdk) o añádelo al PATH." >&2
  exit 1
fi

"$EMXX" -std=c++17 -O2 -Wall -Wextra -fexceptions \
  "$ROOT/wasm/dpx_wasm.cpp" \
  -o "$OUT_DIR/dpx_playground.js" \
  -s MODULARIZE=1 \
  -s EXPORT_NAME="createDetoproxWasm" \
  -s EXPORTED_FUNCTIONS='["_dpx_wasm_version","_dpx_wasm_templates","_dpx_wasm_compile","_dpx_wasm_sim_reset","_dpx_wasm_sim_request"]' \
  -s EXPORTED_RUNTIME_METHODS='["ccall","cwrap"]' \
  -s ALLOW_MEMORY_GROWTH=1 \
  -s ENVIRONMENT='web,node'

echo "WASM generado en $OUT_DIR/dpx_playground.{js,wasm}"
