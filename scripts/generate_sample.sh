#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

mkdir -p sample-data
touch sample-data/.gitkeep

GENERATOR="./build/pll_log_generator"
if [[ -f "${GENERATOR}.exe" ]]; then
  GENERATOR="${GENERATOR}.exe"
fi

if [[ ! -x "$GENERATOR" ]]; then
  echo "pll_log_generator is not built yet. Run: bash scripts/build_native.sh"
  exit 1
fi

COUNT="${1:-100000}"
OUTPUT="${2:-sample-data/sample_100k.log}"
SEED="${3:-42}"

"$GENERATOR" --lines "$COUNT" --output "$OUTPUT" --seed "$SEED"
echo "Generated $OUTPUT with $COUNT lines using seed $SEED."
