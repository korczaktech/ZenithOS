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
command -v cargo >/dev/null 2>&1 || fail "Cargo ausente; necessário para o motor Taffy da NSL."
command -v "$CXX" >/dev/null 2>&1 || fail "Compilador C++ não encontrado: $CXX"
command -v pkg-config >/dev/null 2>&1 || fail "pkg-config ausente."
pkg-config --exists harfbuzz fontconfig || fail "Dependências HarfBuzz/FontConfig ausentes."
[[ -f /usr/include/skia/core/SkSurface.h ]] || fail "Headers Skia ausentes; instale libskia-dev."
[[ -f /usr/include/EGL/egl.h ]] || fail "Headers EGL ausentes; instale libegl-dev."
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
printf '[5/8] Validando e compilando o projeto integrado...\n'
(
  cd "$ROOT"
  NEBULA_BIN="$NEBULA_BIN" \
  NML_BIN="$NML_REPO/build/nml" \
  NSL_BIN="$NSL_REPO/build/nsl" \
  NML_SOURCE_DIR="$NML_REPO/source" \
  NSL_SOURCE_DIR="$NSL_REPO/source" \
  NEBULA_TIMEOUT="$NEBULA_TIMEOUT" \
  CC="$CC" \
  bash "$NEBULA_REPO/tools/nebula-integrate.sh" "$ROOT/nebula.project"
)

[[ -s "$ROOT/build/nebula_app.c" ]] || fail "O driver não gerou build/nebula_app.c."
grep -q 'nebula_zenith_graphics_present' "$ROOT/build/nebula_app.c" || fail "Runtime gráfico Nebula ausente no código gerado."

printf '[6/8] Construindo e validando os motores nativos Taffy, HarfBuzz e Skia...\n'
(
  cd "$NSL_REPO"
  PATH="$(dirname "$NEBULA_BIN"):$PATH" \
  NEBULA="$NEBULA_BIN" \
  NSL_STYLE_IR_V2_PATH="$NSL_REPO/tests/fixtures/app.nslir.v2" \
  bash native/build-and-test.sh
)
[[ -s "$NSL_REPO/native/taffy/target/release/libnsl_native_taffy.so" ]] || fail "Biblioteca Taffy nativa não foi gerada."

printf '[7/8] Ligando o executável Linux com SDL2 e os motores nativos NSL...\n'
read -r -a SDL_CFLAGS <<< "$(sdl2-config --cflags)"
read -r -a SDL_LIBS <<< "$(sdl2-config --libs)"
read -r -a ENGINE_CFLAGS <<< "$(pkg-config --cflags harfbuzz fontconfig)"
read -r -a ENGINE_LIBS <<< "$(pkg-config --libs harfbuzz fontconfig)"
"$CC" -std=c11 -O2 -DNDEBUG -DNEBULA_ENABLE_LINUX_GRAPHICS \
  "${SDL_CFLAGS[@]}" -c "$ROOT/build/nebula_app.c" -o "$ROOT/build/nebula_app.o"
install -m 0755 "$NSL_REPO/native/taffy/target/release/libnsl_native_taffy.so" "$ROOT/build/libnsl_native_taffy.so"
"$CXX" -std=c++20 -O2 -DNDEBUG \
  -I "$NSL_REPO/native/include" -I /usr/include/skia \
  "${ENGINE_CFLAGS[@]}" \
  "$NSL_REPO/native/graphics_bridge.cpp" "$ROOT/build/nebula_app.o" \
  -L "$ROOT/build" -lnsl_native_taffy \
  "${ENGINE_LIBS[@]}" -lskia -lEGL -lGL -ldl -lpthread \
  "${SDL_LIBS[@]}" -lm -Wl,-z,defs -Wl,-rpath,'$ORIGIN' \
  -o "$ROOT/build/nebula_app"
chmod 0755 "$ROOT/build/nebula_app"
rm -f "$ROOT/build/nebula_app.o"

printf '[8/8] Verificando formato e arquitetura do executável...\n'
file "$ROOT/build/nebula_app"
if command -v readelf >/dev/null 2>&1; then
  readelf -h "$ROOT/build/nebula_app" | grep -E 'Class:|Machine:'
fi
printf '\nBuild concluído: %s/build/nebula_app\n' "$ROOT"
printf 'Execute com: %s/build/nebula_app\n' "$ROOT"
printf 'Teste automatizado: SDL_VIDEODRIVER=dummy %s/build/nebula_app --self-test\n' "$ROOT"
