#!/usr/bin/env bash
set -euo pipefail
for tool in clang++ ld.lld lld-link nasm cmake ninja qemu-system-x86_64 gdb python3; do
    command -v "$tool" >/dev/null 2>&1 || { echo "ERRO: ferramenta ausente: $tool" >&2; exit 1; }
done
echo "=== ZenithOS toolchain ==="
clang++ --version | head -n 1
ld.lld --version
lld-link --version
nasm --version
cmake --version | head -n 1
ninja --version
qemu-system-x86_64 --version | head -n 1
gdb --version | head -n 1
python3 --version
