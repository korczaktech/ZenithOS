#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
NEBULA_REPO="${NEBULA_REPO:-$HOME/Nebula}"
NML_REPO="${NML_REPO:-$HOME/Nebula-Markup-Language}"
NSL_REPO="${NSL_REPO:-$HOME/Nebula-Stylish-Language}"
NEBULA_BOOTSTRAP="${NEBULA_BOOTSTRAP:-$NEBULA_REPO/build/nebula-stage2}"
CC="${CC:-cc}"

fail() { printf 'LAB-BUILD-ERROR: %s\n' "$*" >&2; exit 1; }
[[ -x "$NEBULA_BOOTSTRAP" ]] || fail "Bootstrap Stage2 do Nebula não encontrado: $NEBULA_BOOTSTRAP"
command -v "$CC" >/dev/null 2>&1 || fail "Compilador C não encontrado: $CC"
command -v sdl2-config >/dev/null 2>&1 || fail "SDL2 ausente. Instale com: sudo apt install libsdl2-dev"
[[ -d "$NEBULA_REPO/source" ]] || fail "NEBULA_REPO inválido: $NEBULA_REPO"
[[ -d "$NML_REPO/source" ]] || fail "NML_REPO inválido: $NML_REPO"
[[ -d "$NSL_REPO/source" ]] || fail "NSL_REPO inválido: $NSL_REPO"
[[ -f "$NSL_REPO/source/Nebula/source/sistema.nbx" ]] || fail "Submódulo Nebula do NSL ausente; atualize o NSL com submódulos recursivos."
[[ -f "$NSL_REPO/source/Nebula/source/runtime_texto.nbx" ]] || fail "Biblioteca runtime_texto do submódulo NSL ausente."
[[ -f "$NEBULA_REPO/tools/nebula-integrate.sh" ]] || fail "Driver de integração não encontrado no NEBULA_REPO."

mkdir -p "$ROOT/build" "$NEBULA_REPO/build"

printf '[1/7] Recompilando Nebula com o backend Linux atualizado...\n'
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

printf '[2/7] Construindo CLI nativa NML...\n'
(cd "$NML_REPO" && NEBULA="$NEBULA_BIN" bash tools/build-cli.sh "$NML_REPO/build/nml")
[[ -x "$NML_REPO/build/nml" ]] || fail "CLI NML não foi gerada."

printf '[3/7] Construindo CLI nativa NSL...\n'
(cd "$NSL_REPO" && NEBULA="$NEBULA_BIN" bash tools/build-native-cli.sh "$NSL_REPO/build/nsl")
[[ -x "$NSL_REPO/build/nsl" ]] || fail "CLI NSL não foi gerada."

printf '[4/7] Disponibilizando módulos padrão do Nebula para o runtime integrado...\n'
install -m 0644 "$NSL_REPO/source/Nebula/source/sistema.nbx" "$ROOT/src/sistema.nbx"
install -m 0644 "$NSL_REPO/source/Nebula/source/runtime_texto.nbx" "$ROOT/src/runtime_texto.nbx"
install -m 0644 "$NML_REPO/source/zenith_graphics.nbx" "$ROOT/src/zenith_graphics.nbx"
tmp_system="$ROOT/src/sistema.compat.nbx"
cat > "$tmp_system" <<'NEBULA_IMPORTS'
importar runtime_texto(diretorio_de);
importar runtime_texto(juntar_caminho);
importar runtime_texto(caminho_canonico);
importar runtime_texto(caminho_dentro_de);
NEBULA_IMPORTS
cat "$ROOT/src/sistema.nbx" >> "$tmp_system"
mv "$tmp_system" "$ROOT/src/sistema.nbx"
cat >> "$ROOT/src/sistema.nbx" <<'NEBULA_COMPAT'
publico funcao diretorio_de_no_sistema(caminho: texto) -> texto: {
    retornar diretorio_de(caminho);
};
publico funcao juntar_caminho_no_sistema(diretorio: texto, parte: texto) -> texto: {
    retornar juntar_caminho(diretorio, parte);
};
publico funcao caminho_canonico_no_sistema(caminho: texto) -> texto: {
    retornar caminho_canonico(caminho);
};
publico funcao caminho_dentro_de_no_sistema(raiz: texto, caminho: texto) -> booleano: {
    retornar caminho_dentro_de(raiz, caminho);
};
NEBULA_COMPAT

printf '[5/7] Validando e compilando o projeto integrado...\n'
(
  cd "$ROOT"
  NEBULA_BIN="$NEBULA_BIN" \
  NML_BIN="$NML_REPO/build/nml" \
  NSL_BIN="$NSL_REPO/build/nsl" \
  NML_SOURCE_DIR="$NML_REPO/source" \
  NSL_SOURCE_DIR="$NSL_REPO/source" \
  CC="$CC" \
  bash "$NEBULA_REPO/tools/nebula-integrate.sh" "$ROOT/nebula.project"
)

[[ -s "$ROOT/build/nebula_app.c" ]] || fail "O driver não gerou build/nebula_app.c."
grep -q 'nebula_zenith_graphics_present' "$ROOT/build/nebula_app.c" || fail "Runtime gráfico Nebula ausente no código gerado."

printf '[6/7] Compilando executável Linux com backend SDL2...\n'
read -r -a SDL_CFLAGS <<< "$(sdl2-config --cflags)"
read -r -a SDL_LIBS <<< "$(sdl2-config --libs)"
"$CC" -std=c11 -O2 -DNDEBUG -DNEBULA_ENABLE_LINUX_GRAPHICS \
  "${SDL_CFLAGS[@]}" "$ROOT/build/nebula_app.c" \
  -o "$ROOT/build/nebula_app" "${SDL_LIBS[@]}" -lm
chmod 0755 "$ROOT/build/nebula_app"

printf '[7/7] Verificando formato e arquitetura do executável...\n'
file "$ROOT/build/nebula_app"
if command -v readelf >/dev/null 2>&1; then
  readelf -h "$ROOT/build/nebula_app" | grep -E 'Class:|Machine:'
fi
printf '\nBuild concluído: %s/build/nebula_app\n' "$ROOT"
printf 'Execute com: %s/build/nebula_app\n' "$ROOT"
printf 'Teste automatizado: SDL_VIDEODRIVER=dummy %s/build/nebula_app --self-test\n' "$ROOT"
