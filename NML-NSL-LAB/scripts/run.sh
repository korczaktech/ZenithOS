#!/usr/bin/env bash
set -Eeuo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
APP="$ROOT/build/nebula_app"
[[ -x "$APP" ]] || { echo "Aplicativo não encontrado. Execute scripts/build.sh primeiro." >&2; exit 1; }
[[ -f "$ROOT/build/libnsl_native_taffy.so" ]] || { echo "Biblioteca Taffy ausente. Execute scripts/build.sh novamente." >&2; exit 1; }
export LD_LIBRARY_PATH="$ROOT/build:${LD_LIBRARY_PATH:-}"
cd "$ROOT"
exec "$APP" "$@"
