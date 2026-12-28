#!/usr/bin/env bash
set -Eeuo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
RUNNER="$ROOT/scripts/run.sh"
ICON_SOURCE="$ROOT/assets/nml-nsl-lab.svg"
DESKTOP_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
ICON_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/scalable/apps"
DESKTOP_FILE="$DESKTOP_DIR/nml-nsl-lab.desktop"

[[ -x "$ROOT/build/nebula_app" ]] || { echo "Execute scripts/build.sh primeiro." >&2; exit 1; }
[[ -f "$ROOT/build/libnsl_native_taffy.so" ]] || { echo "Biblioteca Taffy ausente; execute scripts/build.sh novamente." >&2; exit 1; }
[[ -f "$ICON_SOURCE" ]] || { echo "Ícone do laboratório ausente." >&2; exit 1; }
mkdir -p "$DESKTOP_DIR" "$ICON_DIR"
install -m 0644 "$ICON_SOURCE" "$ICON_DIR/nml-nsl-lab.svg"
cat > "$DESKTOP_FILE" <<EOF
[Desktop Entry]
Version=1.0
Type=Application
Name=NML + NSL Laboratory
GenericName=Interface Runtime Laboratory
Comment=Laboratório nativo do ecossistema Nebula, NML e NSL
Exec=/usr/bin/env bash "$RUNNER"
Icon=nml-nsl-lab
Terminal=false
StartupNotify=true
Categories=Development;Utility;
EOF
chmod 0644 "$DESKTOP_FILE"
printf 'Atalho instalado: %s\n' "$DESKTOP_FILE"
printf 'O aplicativo deverá aparecer no launcher Linux do ChromeOS após a atualização do menu.\n'
