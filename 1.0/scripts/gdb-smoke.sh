#!/usr/bin/env bash
set -euo pipefail
BUILD_DIR="${1:-build}"
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT_DIR"
command -v qemu-system-x86_64 >/dev/null
command -v gdb >/dev/null
[[ -f "$BUILD_DIR/zenith.elf" ]] || { echo "zenith.elf ausente." >&2; exit 1; }
qemu-system-x86_64 -machine q35 -m 256M -S -gdb tcp::1234 \
    -display none -serial none -monitor none -no-reboot -no-shutdown \
    >"$BUILD_DIR/gdb-qemu.log" 2>&1 &
QEMU_PID=$!
cleanup() { kill "$QEMU_PID" 2>/dev/null || true; wait "$QEMU_PID" 2>/dev/null || true; }
trap cleanup EXIT
sleep 1
gdb -q -batch -ex "set architecture i386:x86-64" \
    -ex "file $BUILD_DIR/zenith.elf" -ex "target remote :1234" \
    -ex "info address kernel_main" -ex "info registers rip rsp" -ex "detach"
echo "PASS: GDB conectou ao QEMU e resolveu símbolos do kernel."
