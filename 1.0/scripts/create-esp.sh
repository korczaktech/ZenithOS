#!/usr/bin/env bash
set -euo pipefail
BUILD_DIR="${1:-build}"
IMAGE="$BUILD_DIR/zenith-esp.img"
mkdir -p "$BUILD_DIR"
[[ -f "$BUILD_DIR/BOOTX64.EFI" && -f "$BUILD_DIR/zenith.elf" ]] || { echo "ZBL/kernel ausente" >&2; exit 1; }
rm -f "$IMAGE"
truncate -s 64M "$IMAGE"
mkfs.fat -F 32 -n ZENITHESP "$IMAGE" >/dev/null
mmd -i "$IMAGE" ::/EFI ::/EFI/BOOT
mcopy -i "$IMAGE" "$BUILD_DIR/BOOTX64.EFI" ::/EFI/BOOT/BOOTX64.EFI
mcopy -i "$IMAGE" "$BUILD_DIR/zenith.elf" ::/zenith.elf
printf 'ESP criada com ZBL e kernel: %s\n' "$IMAGE"
