#!/usr/bin/env bash
set -euo pipefail
BUILD_DIR="${1:-build}"
IMAGE="$BUILD_DIR/zenith-esp.img"
ESP_DIR="$BUILD_DIR/esp-root"
mkdir -p "$BUILD_DIR" "$ESP_DIR/EFI/BOOT"
cp "$BUILD_DIR/BOOTX64.EFI" "$ESP_DIR/EFI/BOOT/BOOTX64.EFI"
rm -f "$IMAGE"
truncate -s 64M "$IMAGE"
mkfs.fat -F 32 -n ZENITHESP "$IMAGE" >/dev/null
mmd -i "$IMAGE" ::/EFI ::/EFI/BOOT
mcopy -i "$IMAGE" "$ESP_DIR/EFI/BOOT/BOOTX64.EFI" ::/EFI/BOOT/BOOTX64.EFI
printf 'ESP criada: %s\n' "$IMAGE"
