#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="${1:?Uso: package-single-file.sh <diretorio-da-distribuicao> <saida.run>}"
OUTPUT="${2:?Uso: package-single-file.sh <diretorio-da-distribuicao> <saida.run>}"
ROOT="$(cd "$ROOT" && pwd -P)"
OUTPUT="$(mkdir -p "$(dirname "$OUTPUT")" && cd "$(dirname "$OUTPUT")" && pwd -P)/$(basename "$OUTPUT")"
APP="$ROOT/NML-NSL-LAB"
BIN="$APP/build/nebula_app"

[[ -x "$BIN" ]] || { echo "Executável do laboratório ausente: $BIN" >&2; exit 1; }
command -v ldd >/dev/null
command -v tar >/dev/null
command -v sha256sum >/dev/null

mkdir -p "$APP/lib"
declare -A COPIED=()

is_system_runtime() {
  case "$(basename "$1")" in
    linux-vdso.so.*|ld-linux*.so.*|libc.so.*|libm.so.*|libpthread.so.*|libdl.so.*|librt.so.*|libresolv.so.*|libnss_*.so.*|libutil.so.*)
      return 0 ;;
    *) return 1 ;;
  esac
}

bundle_dependencies() {
  local elf="$1" line path name dest dep_re absolute_re
  dep_re='=>[[:space:]]+(/[^[:space:]]+)'
  absolute_re='^[[:space:]]*(/[^[:space:]]+)'
  while IFS= read -r line; do
    path=""
    if [[ "$line" =~ $dep_re ]]; then
      path="${BASH_REMATCH[1]}"
    elif [[ "$line" =~ $absolute_re ]]; then
      path="${BASH_REMATCH[1]}"
    fi
    [[ -n "$path" && -f "$path" ]] || continue
    is_system_runtime "$path" && continue
    name="$(basename "$path")"
    [[ -n "${COPIED[$name]:-}" ]] && continue
    COPIED[$name]=1
    dest="$APP/lib/$name"
    cp -L "$path" "$dest"
    chmod 0644 "$dest"
    bundle_dependencies "$dest"
  done < <(ldd "$elf" 2>/dev/null || true)
}

echo "Coletando bibliotecas dinâmicas do aplicativo..."
bundle_dependencies "$BIN"

if [[ -d /usr/share/fonts/truetype/dejavu ]]; then
  mkdir -p "$APP/assets/fonts"
  cp -L /usr/share/fonts/truetype/dejavu/*.ttf "$APP/assets/fonts/" 2>/dev/null || true
fi

cat > "$APP/LEIA-ME-EXECUCAO.txt" <<'INFO'
NML + NSL Laboratory — Linux x86_64

Como executar:
1. Torne este arquivo executável, se necessário: chmod +x NML-NSL-LAB.run
2. Execute: ./NML-NSL-LAB.run

O aplicativo extrai seus componentes para ~/.cache/nml-nsl-lab e abre a janela.
Não é necessário clonar Nebula, NML, NSL ou ZenithOS nem instalar ferramentas de compilação.
Requer Linux x86_64 com glibc e um ambiente gráfico compatível com SDL2.
INFO

MARKER="__NML_NSL_LAB_PAYLOAD_BELOW__"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
tar -C "$ROOT" -czf "$TMP/payload.tar.gz" NML-NSL-LAB

cat > "$OUTPUT" <<'LAUNCHER'
#!/usr/bin/env bash
set -Eeuo pipefail
MARKER="__NML_NSL_LAB_PAYLOAD_BELOW__"
LINE="$(awk -v marker="$MARKER" '$0 == marker { print NR + 1; exit }' "$0")"
[[ -n "$LINE" ]] || { echo "Pacote inválido: payload ausente." >&2; exit 1; }
HASH="$(sha256sum "$0" | awk '{print $1}')"
CACHE_ROOT="${XDG_CACHE_HOME:-$HOME/.cache}/nml-nsl-lab"
APPDIR="$CACHE_ROOT/$HASH"
if [[ ! -x "$APPDIR/NML-NSL-LAB/build/nebula_app" ]]; then
  mkdir -p "$CACHE_ROOT"
  STAGING="$CACHE_ROOT/.extract-$HASH-$$"
  rm -rf "$STAGING"
  mkdir -p "$STAGING"
  tail -n +"$LINE" "$0" | tar -xz -C "$STAGING"
  [[ -x "$STAGING/NML-NSL-LAB/build/nebula_app" ]] || {
    rm -rf "$STAGING"
    echo "Não foi possível extrair o aplicativo." >&2
    exit 1
  }
  rm -rf "$APPDIR"
  mv "$STAGING/NML-NSL-LAB" "$APPDIR"
  rmdir "$STAGING"
fi
export LD_LIBRARY_PATH="$APPDIR/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export NML_LAB_ASSET_DIR="$APPDIR/assets"
cd "$APPDIR"
exec "$APPDIR/build/nebula_app" "$@"
LAUNCHER
printf '%s\n' "$MARKER" >> "$OUTPUT"
cat "$TMP/payload.tar.gz" >> "$OUTPUT"
chmod 0755 "$OUTPUT"
echo "Executável único criado: $OUTPUT"
file "$OUTPUT"
