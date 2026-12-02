#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT_DIR"
bash scripts/toolchain-info.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
bash scripts/uefi-smoke.sh build
bash scripts/gdb-smoke.sh build
echo "PASS: todas as validações locais da Fase 2 terminaram."
