#!/usr/bin/env bash
set -Eeuo pipefail
DATA_DIR="${XDG_DATA_HOME:-$HOME/.local/share}"
rm -f "$DATA_DIR/applications/nml-nsl-lab.desktop"
rm -f "$DATA_DIR/icons/hicolor/scalable/apps/nml-nsl-lab.svg"
printf 'Atalho do NML + NSL Laboratory removido.\n'
