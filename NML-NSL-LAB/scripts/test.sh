#!/usr/bin/env bash
set -Eeuo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
APP="$ROOT/build/nebula_app"
[[ -x "$APP" ]] || { echo "Aplicativo não encontrado. Execute scripts/build.sh primeiro." >&2; exit 1; }
cd "$ROOT"
export SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-dummy}"
"$APP" --self-test
