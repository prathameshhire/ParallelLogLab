#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure

create_windows_wrapper() {
  local exe_path="$1"
  local wrapper_path="$2"

  if [[ -f "$exe_path" && ! -f "$wrapper_path" ]]; then
    cat > "$wrapper_path" <<'EOF'
#!/usr/bin/env sh
DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
exec "$DIR/$(basename "$0").exe" "$@"
EOF
    chmod +x "$wrapper_path"
  fi
}

create_windows_wrapper "build/pll.exe" "build/pll"
create_windows_wrapper "build/pll_log_generator.exe" "build/pll_log_generator"
