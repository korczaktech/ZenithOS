#!/usr/bin/env bash
set -Eeuo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
ZENITH_ROOT="$(cd "$ROOT/.." && pwd -P)"
NEBULA_REPO="${NEBULA_REPO:-$HOME/Nebula}"
NML_REPO="${NML_REPO:-$HOME/Nebula-Markup-Language}"
NSL_REPO="${NSL_REPO:-$HOME/Nebula-Stylish-Language}"
NEBULA_BIN="${NEBULA_BIN:-nebula}"
CC="${CC:-cc}"

fail(){ printf 'LAB-BUILD-ERROR: %s\n' "$*" >&2; exit 1; }
command -v "$NEBULA_BIN" >/dev/null 2>&1 || fail "Nebula não encontrado: $NEBULA_BIN"
command -v "$CC" >/dev/null 2>&1 || fail "Compilador C não encontrado: $CC"
[[ -d "$NEBULA_REPO/source" ]] || fail "NEBULA_REPO inválido: $NEBULA_REPO"
[[ -d "$NML_REPO/source" ]] || fail "NML_REPO inválido: $NML_REPO"
[[ -d "$NSL_REPO/source" ]] || fail "NSL_REPO inválido: $NSL_REPO"
[[ -f "$NEBULA_ROOT/../Nebula/tools/nebula-integrate.sh" ]] && DRIVER="$NEBULA_ROOT/../Nebula/tools/nebula-integrate.sh" || DRIVER="$NEBULA_REPO/tools/nebula-integrate.sh"
[[ -f "$DRIVER" ]] || fail "Driver de integração não encontrado: $DRIVER"

printf '[1/3] Construindo CLI NML...\n'
(cd "$NML_REPO" && bash tools/build-cli.sh)
printf '[2/3] Validando CLI NSL...\n'
[[ -f "$NSL_REPO/tools/nsl-cli.sh" ]] || fail "Launcher NSL ausente."
printf '[3/3] Compilando projeto Nebula + NML + NSL...\n'
(
  cd "$ROOT"
  NEBULA_BIN="$NEBULA_BIN" \
  NML_BIN="$NML_REPO/build/nml" \
  NSL_BIN="$NSL_REPO/tools/nsl-cli.sh" \
  NML_SOURCE_DIR="$NML_REPO/source" \
  NSL_SOURCE_DIR="$NSL_REPO/source" \
  CC="$CC" \
  bash "$DRIVER" "$ROOT/nebula.project"
)
printf 'Build do núcleo integrado concluído: %s/build/nebula_app\n' "$ROOT"
