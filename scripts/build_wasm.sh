#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DIST_DIR="$ROOT_DIR/web/dist"

mkdir -p "$DIST_DIR"

# Copy the static frontend. These files are intentionally plain HTML/CSS/JS with no CDN dependencies.
cp "$ROOT_DIR/web/src/index.html" "$DIST_DIR/index.html"
cp "$ROOT_DIR/web/src/app.js" "$DIST_DIR/app.js"
cp "$ROOT_DIR/web/src/analyzer.worker.js" "$DIST_DIR/analyzer.worker.js"
cp "$ROOT_DIR/web/src/styles.css" "$DIST_DIR/styles.css"
cp "$ROOT_DIR/web/src/_headers" "$DIST_DIR/_headers"

if ! command -v em++ >/dev/null 2>&1; then
  cat >&2 <<'EOF'
error: em++ was not found on PATH.

Install and activate Emscripten before building the WebAssembly demo:
  git clone https://github.com/emscripten-core/emsdk.git
  cd emsdk
  ./emsdk install latest
  ./emsdk activate latest
  source ./emsdk_env.sh

Then rerun:
  bash scripts/build_wasm.sh
EOF
  exit 1
fi

SOURCES=(
  "$ROOT_DIR/src/core/log_parser.cpp"
  "$ROOT_DIR/src/core/analyzer.cpp"
  "$ROOT_DIR/src/core/json_writer.cpp"
  "$ROOT_DIR/src/threading/thread_pool.cpp"
  "$ROOT_DIR/src/threading/parallel_analyzer.cpp"
  "$ROOT_DIR/src/wasm/bindings.cpp"
)

# Emscripten pthreads require cross-origin isolation headers when served in a browser.
# The copied _headers file enables COOP/COEP for hosts such as Cloudflare Pages.
em++ "${SOURCES[@]}" \
  -I"$ROOT_DIR/src" \
  -O3 \
  -std=c++20 \
  -pthread \
  -sPTHREAD_POOL_SIZE=navigator.hardwareConcurrency \
  -sALLOW_MEMORY_GROWTH=1 \
  -sMODULARIZE=1 \
  -sEXPORT_NAME=createParallelLogLabModule \
  '-sEXPORTED_FUNCTIONS=["_pll_analyze_json","_pll_free_string","_malloc","_free"]' \
  '-sEXPORTED_RUNTIME_METHODS=["UTF8ToString","stringToUTF8","lengthBytesUTF8"]' \
  -o "$DIST_DIR/parallel_log_lab.js"

echo "WASM build complete:"
echo "  $DIST_DIR/parallel_log_lab.js"
echo "  $DIST_DIR/parallel_log_lab.wasm"
