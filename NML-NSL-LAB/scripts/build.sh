#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
NEBULA_REPO="${NEBULA_REPO:-$HOME/Nebula}"
NML_REPO="${NML_REPO:-$HOME/Nebula-Markup-Language}"
NSL_REPO="${NSL_REPO:-$HOME/Nebula-Stylish-Language}"
NEBULA_BOOTSTRAP="${NEBULA_BOOTSTRAP:-$NEBULA_REPO/build/nebula-stage2}"
CC="${CC:-cc}"
CXX="${CXX:-c++}"
NEBULA_TIMEOUT="${NEBULA_TIMEOUT:-1800}"

fail() { printf 'LAB-BUILD-ERROR: %s\n' "$*" >&2; exit 1; }
[[ -x "$NEBULA_BOOTSTRAP" ]] || fail "Bootstrap Stage2 do Nebula não encontrado: $NEBULA_BOOTSTRAP"
command -v "$CC" >/dev/null 2>&1 || fail "Compilador C não encontrado: $CC"
command -v sdl2-config >/dev/null 2>&1 || fail "SDL2 ausente. Instale com: sudo apt install libsdl2-dev"
command -v python3 >/dev/null 2>&1 || fail "Python 3 ausente. Instale com: sudo apt install python3."
command -v file >/dev/null 2>&1 || fail "Utilitário file ausente. Instale com: sudo apt install file."
command -v ldd >/dev/null 2>&1 || fail "Utilitário ldd ausente; verifique a instalação de libc-bin."

LAB_NATIVE_ENGINES="${LAB_NATIVE_ENGINES:-auto}"
tem_motores_nativos_completos() {
  command -v cargo >/dev/null 2>&1 || return 1
  command -v "$CXX" >/dev/null 2>&1 || return 1
  command -v pkg-config >/dev/null 2>&1 || return 1
  pkg-config --exists harfbuzz fontconfig || return 1
  [[ -f /usr/include/skia/core/SkSurface.h ]] || return 1
  [[ -f /usr/include/EGL/egl.h ]] || return 1
  if command -v ldconfig >/dev/null 2>&1 && ldconfig -p 2>/dev/null | grep -q 'libskia[.]so'; then
    return 0
  fi
  find /usr/lib /usr/local/lib \( -name 'libskia.so*' -o -name 'libskia.a' \) -print -quit 2>/dev/null | grep -q .
}
if [[ "$LAB_NATIVE_ENGINES" == "auto" ]]; then
  if tem_motores_nativos_completos; then
    LAB_NATIVE_ENGINES="full"
  else
    LAB_NATIVE_ENGINES="core"
  fi
fi
case "$LAB_NATIVE_ENGINES" in
  full)
    command -v cargo >/dev/null 2>&1 || fail "Modo full exige Cargo/Rust para o motor Taffy."
    command -v "$CXX" >/dev/null 2>&1 || fail "Modo full exige compilador C++: $CXX"
    command -v pkg-config >/dev/null 2>&1 || fail "Modo full exige pkg-config."
    pkg-config --exists harfbuzz fontconfig || fail "Modo full exige HarfBuzz e FontConfig."
    [[ -f /usr/include/skia/core/SkSurface.h ]] || fail "Modo full exige Skia; libskia-dev não está instalado."
    [[ -f /usr/include/EGL/egl.h ]] || fail "Modo full exige EGL; instale libegl-dev."
    if ! { (command -v ldconfig >/dev/null 2>&1 && ldconfig -p 2>/dev/null | grep -q 'libskia[.]so') || find /usr/lib /usr/local/lib \( -name 'libskia.so*' -o -name 'libskia.a' \) -print -quit 2>/dev/null | grep -q .; }; then
      fail "Modo full exige a biblioteca Skia (libskia.so ou libskia.a)."
    fi
    ;;
  core)
    ;;
  *)
    fail "LAB_NATIVE_ENGINES deve ser auto, core ou full."
    ;;
esac
printf 'LAB_NATIVE_ENGINES=%s\n' "$LAB_NATIVE_ENGINES"
[[ -d "$NEBULA_REPO/source" ]] || fail "NEBULA_REPO inválido: $NEBULA_REPO"
[[ -d "$NML_REPO/source" ]] || fail "NML_REPO inválido: $NML_REPO"
[[ -d "$NSL_REPO/source" ]] || fail "NSL_REPO inválido: $NSL_REPO"
[[ -d "$NSL_REPO/source/Nebula" ]] || fail "Submódulo Nebula do NSL ausente; execute git submodule update --init --recursive."
[[ -f "$NEBULA_REPO/tools/nebula-integrate.sh" ]] || fail "Driver de integração não encontrado no NEBULA_REPO."

printf '[0/8] Sincronizando a biblioteca padrão Nebula nos submódulos NML/NSL...\n'
if [[ -d "$NML_REPO/source/Nebula" ]]; then
  mkdir -p "$NML_REPO/source/Nebula/source"
  cp -a "$NEBULA_REPO/source/." "$NML_REPO/source/Nebula/source/"
fi
mkdir -p "$NSL_REPO/source/Nebula/source"
cp -a "$NEBULA_REPO/source/." "$NSL_REPO/source/Nebula/source/"

mkdir -p "$ROOT/build" "$NEBULA_REPO/build"
if [[ "$LAB_NATIVE_ENGINES" == "core" ]]; then
  rm -f "$ROOT/build/libnsl_native_taffy.so"
fi
export LAB_NATIVE_ENGINES

printf '[1/8] Recompilando Nebula com o backend Linux atualizado...\n'
(
  cd "$NEBULA_REPO"
  "$NEBULA_BOOTSTRAP" check source/main.nbx
  "$NEBULA_BOOTSTRAP" emit-c source/main.nbx -o "$NEBULA_REPO/build/nebula.c"
)
"$CC" -std=c11 -O2 "$NEBULA_REPO/build/nebula.c" -o "$NEBULA_REPO/build/nebula" -lm
chmod 0755 "$NEBULA_REPO/build/nebula"
NEBULA_BIN="$NEBULA_REPO/build/nebula"
export NEBULA_BIN
export NEBULA="$NEBULA_BIN"
export CC
export CXX
export PATH="$(dirname "$NEBULA_BIN"):$PATH"

printf '[2/8] Construindo CLI nativa NML...\n'
(cd "$NML_REPO" && NEBULA="$NEBULA_BIN" bash tools/build-cli.sh "$NML_REPO/build/nml")
[[ -x "$NML_REPO/build/nml" ]] || fail "CLI NML não foi gerada."

printf '[3/8] Construindo CLI nativa NSL...\n'
(cd "$NSL_REPO" && NEBULA="$NEBULA_BIN" NEBULA_TIMEOUT="$NEBULA_TIMEOUT" CFLAGS="-std=c11 -O0 -DNDEBUG" bash tools/build-native-cli.sh "$NSL_REPO/build/nsl")
[[ -x "$NSL_REPO/build/nsl" ]] || fail "CLI NSL não foi gerada."

printf '[4/8] Disponibilizando módulos padrão do Nebula para o runtime integrado...\n'
install -m 0644 "$NEBULA_REPO/source/sistema.nbx" "$ROOT/src/sistema.nbx"
install -m 0644 "$NEBULA_REPO/source/runtime_texto.nbx" "$ROOT/src/runtime_texto.nbx"
install -m 0644 "$NML_REPO/source/zenith_graphics.nbx" "$ROOT/src/zenith_graphics.nbx"

printf '[4.5/8] Calculando a chave de cache do código C gerado pelo Nebula...\n'
LAB_C_CACHE_KEY="$(
  {
    sha256sum "$NEBULA_BOOTSTRAP" "$ROOT/src/main.nbx" "$ROOT/nebula.project" "$NEBULA_REPO/tools/nebula-integrate.sh"
    find "$NEBULA_REPO/source" "$NML_REPO/source" "$NSL_REPO/source" -type f -name '*.nbx' -print0 | sort -z | xargs -0 -r sha256sum
  } | sha256sum | awk '{print $1}'
)"
LAB_C_CACHE_FILE="$ROOT/build/nebula_app.c.cache"
LAB_C_CACHE_KEY_FILE="$ROOT/build/nebula_app.c.cache-key"
LAB_NEBULA_WRAPPER="$ROOT/build/nebula-cache-wrapper.sh"
cat > "$LAB_NEBULA_WRAPPER" <<'NEBULA_WRAPPER'
#!/usr/bin/env bash
set -Eeuo pipefail
if [[ "${1:-}" != "emit-c" || "${2:-}" != "src/main.nbx" ]]; then
  exec "${LAB_REAL_NEBULA:?}" "$@"
fi
original_args=("$@")
output_file=""
while (($#)); do
  if [[ "$1" == "-o" && $# -ge 2 ]]; then
    output_file="$2"
    break
  fi
  shift
done
[[ -n "$output_file" ]] || { echo "LAB-C-CACHE-ERROR: destino de emit-c ausente." >&2; exit 2; }
if [[ -s "${LAB_C_CACHE_FILE:?}" && -s "${LAB_C_CACHE_KEY_FILE:?}" ]] &&
   [[ "$(cat "$LAB_C_CACHE_KEY_FILE")" == "${LAB_C_CACHE_KEY:?}" ]]; then
  cp "$LAB_C_CACHE_FILE" "$output_file"
  printf 'NEBULA-C-CACHE-HIT: código C integrado reutilizado.\n'
  exit 0
fi
"${LAB_REAL_NEBULA:?}" "${original_args[@]}" --no-opt
[[ -s "$output_file" ]] || { echo "LAB-C-CACHE-ERROR: Nebula não gerou o código C esperado." >&2; exit 3; }
cp "$output_file" "$LAB_C_CACHE_FILE"
printf '%s\n' "${LAB_C_CACHE_KEY:?}" > "$LAB_C_CACHE_KEY_FILE"
printf 'NEBULA-C-CACHE-MISS: código C integrado armazenado para os próximos builds.\n'
NEBULA_WRAPPER
chmod 0755 "$LAB_NEBULA_WRAPPER"
export LAB_REAL_NEBULA="$NEBULA_BIN"
export LAB_C_CACHE_FILE LAB_C_CACHE_KEY_FILE LAB_C_CACHE_KEY

if [[ "$LAB_NATIVE_ENGINES" == "full" ]]; then
  printf '[5/8] Construindo e testando os motores nativos NSL (Taffy/HarfBuzz/Skia)...\n'
  (
    cd "$NSL_REPO"
    PATH="$(dirname "$NEBULA_BIN"):$PATH" \
    NEBULA="$NEBULA_BIN" \
    NSL_STYLE_IR_V2_PATH="$NSL_REPO/tests/fixtures/app.nslir.v2" \
    bash native/build-and-test.sh
  )
  [[ -s "$NSL_REPO/native/taffy/target/release/libnsl_native_taffy.so" ]] || fail "Biblioteca Taffy nativa não foi gerada."
  install -m 0755 "$NSL_REPO/native/taffy/target/release/libnsl_native_taffy.so" "$ROOT/build/libnsl_native_taffy.so"
else
  printf '[5/8] Modo core: NSL Style-IR e runtime Nebula serão testados sem a dependência Skia do sistema.\n'
  printf '      Os motores Taffy/HarfBuzz/Skia continuam cobertos pelo job full do CI.\n'
fi

printf '[6/8] Preparando o linker Linux da aplicação integrada (modo %s)...\n' "$LAB_NATIVE_ENGINES"
read -r -a SDL_CFLAGS <<< "$(sdl2-config --cflags)"
read -r -a SDL_LIBS <<< "$(sdl2-config --libs)"
LAB_LINKER="$ROOT/build/nml-nsl-lab-linker.sh"
cat > "$LAB_LINKER" <<'LINKER'
#!/usr/bin/env bash
set -Eeuo pipefail
source_file=""
output_file=""
while (($#)); do
  case "$1" in
    -o)
      (($# >= 2)) || { echo "LAB-LINK-ERROR: argumento -o sem destino." >&2; exit 2; }
      output_file="$2"
      shift 2
      ;;
    *.c)
      source_file="$1"
      shift
      ;;
    *)
      shift
      ;;
  esac
done
[[ -n "$source_file" && -s "$source_file" && -n "$output_file" ]] || {
  echo "LAB-LINK-ERROR: chamada do linker integrada inválida." >&2
  exit 2
}
object_file="${output_file}.integration.o"
read -r -a sdl_cflags <<< "$(sdl2-config --cflags)"
read -r -a sdl_libs <<< "$(sdl2-config --libs)"
"${LAB_REAL_CC:?}" -std=c11 -O2 -DNDEBUG -DNEBULA_ENABLE_LINUX_GRAPHICS \
  -ffunction-sections -fdata-sections "${sdl_cflags[@]}" -c "$source_file" -o "$object_file"
if [[ "${LAB_NATIVE_ENGINES:-core}" == "full" ]]; then
  read -r -a engine_cflags <<< "$(pkg-config --cflags harfbuzz fontconfig)"
  read -r -a engine_libs <<< "$(pkg-config --libs harfbuzz fontconfig)"
  "${LAB_REAL_CXX:?}" -std=c++20 -O2 -DNDEBUG \
    -I "${LAB_NSL_REPO:?}/native/include" -I /usr/include/skia \
    "${engine_cflags[@]}" \
    "${LAB_NSL_REPO}/native/graphics_bridge.cpp" "$object_file" \
    -L "${LAB_ROOT:?}/build" -lnsl_native_taffy \
    "${engine_libs[@]}" -lskia -lEGL -lGL -ldl -lpthread \
    "${sdl_libs[@]}" -lm -Wl,--gc-sections -Wl,-z,defs -Wl,-rpath,'$ORIGIN' \
    -o "$output_file"
else
  "${LAB_REAL_CC}" "$object_file" "${sdl_libs[@]}" -lm \
    -Wl,--gc-sections -Wl,-z,defs -o "$output_file"
fi
rm -f "$object_file"
LINKER
chmod 0755 "$LAB_LINKER"
export LAB_REAL_CC="$CC"
export LAB_REAL_CXX="$CXX"
export LAB_NSL_REPO="$NSL_REPO"
export LAB_ROOT="$ROOT"

printf '[7/8] Validando e compilando o projeto integrado (modo %s)...\n' "$LAB_NATIVE_ENGINES"
(
  cd "$ROOT"
  NEBULA_BIN="$LAB_NEBULA_WRAPPER" \
  NML_BIN="$NML_REPO/build/nml" \
  NSL_BIN="$NSL_REPO/build/nsl" \
  NML_SOURCE_DIR="$NML_REPO/source" \
  NSL_SOURCE_DIR="$NSL_REPO/source" \
  NEBULA_TIMEOUT="$NEBULA_TIMEOUT" \
  CC="$LAB_LINKER" \
  bash "$NEBULA_REPO/tools/nebula-integrate.sh" "$ROOT/nebula.project"
)
[[ -s "$ROOT/build/nebula_app.c" ]] || fail "O driver não gerou build/nebula_app.c."
grep -q 'nebula_zenith_graphics_present' "$ROOT/build/nebula_app.c" || fail "Runtime gráfico Nebula ausente no código gerado."
[[ -x "$ROOT/build/nebula_app" ]] || fail "O linker integrado não gerou o executável final."

printf '[8/8] Verificando formato, dependências e arquitetura do executável...\n'
file "$ROOT/build/nebula_app"
ldd "$ROOT/build/nebula_app" | tee "$ROOT/build/nebula_app.ldd"
! grep -q 'not found' "$ROOT/build/nebula_app.ldd" || fail "O executável possui dependências dinâmicas ausentes."
if command -v readelf >/dev/null 2>&1; then
  readelf -h "$ROOT/build/nebula_app" | grep -E 'Class:.*ELF64|Machine:.*X86-64' || fail "Arquitetura do executável incompatível."
  if [[ "$LAB_NATIVE_ENGINES" == "full" ]]; then
    readelf -d "$ROOT/build/nebula_app" | grep -q '\$ORIGIN' || fail "RPATH relativo da biblioteca Taffy ausente."
  fi
fi
printf '\nBuild concluído (%s): %s/build/nebula_app\n' "$LAB_NATIVE_ENGINES" "$ROOT"
printf 'Execute com: %s/build/nebula_app\n' "$ROOT"
printf 'Teste automatizado: SDL_VIDEODRIVER=dummy %s/build/nebula_app --self-test\n' "$ROOT"
