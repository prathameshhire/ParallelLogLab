#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
EMSDK_VERSION="${EMSDK_VERSION:-3.1.64}"
EMSDK_DIR="${EMSDK_DIR:-$ROOT_DIR/.emsdk}"

print_emscripten_help() {
  cat >&2 <<EOF
error: em++ was not found on PATH.

Cloudflare Pages needs Emscripten to compile the pthread-enabled WebAssembly demo.

Option 1: provide em++ in the build image, then run:
  bash scripts/cloudflare_build.sh

Option 2: let this script install a pinned emsdk version during the build:
  INSTALL_EMSDK=1 bash scripts/cloudflare_build.sh

Pinned emsdk version: ${EMSDK_VERSION}
Build output directory: web/dist
EOF
}

install_emsdk_if_requested() {
  if [[ "${INSTALL_EMSDK:-0}" != "1" ]]; then
    return 1
  fi

  if ! command -v git >/dev/null 2>&1; then
    echo "error: INSTALL_EMSDK=1 requires git on PATH." >&2
    return 1
  fi

  if [[ ! -d "$EMSDK_DIR/.git" ]]; then
    echo "Cloning emsdk into $EMSDK_DIR..."
    git clone https://github.com/emscripten-core/emsdk.git "$EMSDK_DIR"
  fi

  echo "Installing and activating emsdk ${EMSDK_VERSION}..."
  "$EMSDK_DIR/emsdk" install "$EMSDK_VERSION"
  "$EMSDK_DIR/emsdk" activate "$EMSDK_VERSION"

  # shellcheck disable=SC1091
  source "$EMSDK_DIR/emsdk_env.sh"
}

cd "$ROOT_DIR"

if ! command -v em++ >/dev/null 2>&1; then
  if ! install_emsdk_if_requested; then
    print_emscripten_help
    exit 1
  fi
fi

if ! command -v em++ >/dev/null 2>&1; then
  print_emscripten_help
  exit 1
fi

bash "$ROOT_DIR/scripts/build_wasm.sh"
