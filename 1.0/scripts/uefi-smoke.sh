#!/usr/bin/env bash
set -euo pipefail
BUILD_DIR="${1:-build}"
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT_DIR"
for tool in qemu-system-x86_64 mkfs.fat mmd mcopy timeout; do
    command -v "$tool" >/dev/null 2>&1 || { echo "Ferramenta ausente: $tool" >&2; exit 1; }
done
[[ -f "$BUILD_DIR/BOOTX64.EFI" ]] || { echo "BOOTX64.EFI ausente; compile primeiro." >&2; exit 1; }
OVMF_CODE="${OVMF_CODE:-}"
OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then
    for p in /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/OVMF/OVMF_CODE.fd /usr/share/edk2/ovmf/OVMF_CODE.fd; do
        [[ -f "$p" ]] && OVMF_CODE="$p" && break
    done
fi
if [[ -z "$OVMF_VARS" ]]; then
    for p in /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/OVMF/OVMF_VARS.fd /usr/share/edk2/ovmf/OVMF_VARS.fd; do
        [[ -f "$p" ]] && OVMF_VARS="$p" && break
    done
fi
[[ -f "$OVMF_CODE" && -f "$OVMF_VARS" ]] || { echo "OVMF ausente; defina OVMF_CODE e OVMF_VARS." >&2; exit 1; }
bash scripts/create-esp.sh "$BUILD_DIR"
cp "$OVMF_VARS" "$BUILD_DIR/OVMF_VARS.fd"
LOG="$BUILD_DIR/uefi-smoke.log"
rm -f "$LOG"
set +e
timeout 20s qemu-system-x86_64 -machine q35 -m 256M \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    -drive if=pflash,format=raw,file="$BUILD_DIR/OVMF_VARS.fd" \
    -drive if=none,id=esp,format=raw,file="$BUILD_DIR/zenith-esp.img" \
    -device qemu-xhci -device usb-storage,drive=esp \
    -serial "file:$LOG" -display none -monitor none -no-reboot -no-shutdown
QEMU_STATUS=$?
set -e
if ! grep -q "ZENITH_UEFI_APPLICATION_OK" "$LOG"; then
    echo "Aplicação UEFI não confirmou execução. Log:" >&2
    cat "$LOG" >&2 || true
    exit 1
fi
echo "PASS: OVMF executou a aplicação EFI (QEMU exit=$QEMU_STATUS)."
