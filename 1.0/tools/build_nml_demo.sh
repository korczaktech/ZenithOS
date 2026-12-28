#!/usr/bin/env bash
set -euo pipefail

NML_REPOSITORY="${1:?path to Nebula Markup Language checkout required}"
OUTPUT_ELF="${2:?output ELF path required}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="$(dirname "$OUTPUT_ELF")/nml-demo-build"
mkdir -p "$WORK"

cd "$NML_REPOSITORY"
nebula check source/main.nbx
nebula check source/zenith_demo.nbx
echo "NML_DEMO_SEMANTICS_OK"
nebula emit-c source/zenith_demo.nbx -o "$WORK/zenith_demo.c"
echo "NML_DEMO_C_GENERATED"
# This demo runs as one user thread; the current ELF loader has no PT_TLS support.
# Lower Nebula's per-thread error slots to process-local storage for this target.
sed -i 's/_Thread_local //g' "$WORK/zenith_demo.c"
echo "NML_DEMO_TLS_LOWERED"

clang -std=c11 -O2 -ffreestanding -fno-builtin -fno-stack-protector \
  -fno-pic -fno-pie -fno-unwind-tables -fno-asynchronous-unwind-tables \
  -mno-red-zone -mno-mmx -mcmodel=large -fno-vectorize -fno-slp-vectorize \
  -ffunction-sections -fdata-sections -D__ZENITHOS__ -D_XOPEN_SOURCE=700 -DPATH_MAX=4096 \
  -c "$WORK/zenith_demo.c" -o "$WORK/zenith_demo.o"
# User space follows the x86-64 SysV ABI: SSE2 is part of the baseline.
# The kernel remains compiled with -mno-sse/-mno-sse2 in KERNEL_FLAGS.
clang -std=c11 -O2 -ffreestanding -fno-builtin -fno-stack-protector \
  -fno-pic -fno-pie -fno-unwind-tables -fno-asynchronous-unwind-tables \
  -mno-red-zone -mno-mmx -msse2 -mcmodel=large \
  -ffunction-sections -fdata-sections \
  -c "$ROOT/user/nml_runtime.c" -o "$WORK/nml_runtime.o"
clang -c -fno-pic -fno-pie "$ROOT/user/nml_start.S" -o "$WORK/nml_start.o"

ld.lld -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 \
  --gc-sections -T "$ROOT/user/nml_demo.ld" \
  "$WORK/nml_start.o" "$WORK/zenith_demo.o" "$WORK/nml_runtime.o" \
  -o "$OUTPUT_ELF"

readelf -h "$OUTPUT_ELF" | grep -q "EXEC"
if readelf -l "$OUTPUT_ELF" | grep -q "INTERP"; then
  echo "NML demo ELF must be statically linked"
  exit 1
fi
if ! readelf -lW "$OUTPUT_ELF" | awk '$1 == "LOAD" { if ($0 ~ /RW/) writable = 1; if ($0 ~ /W/ && $0 ~ /E/) writable_executable = 1 } END { exit !(writable && !writable_executable) }'; then
  echo "NML demo ELF requires a writable, non-executable PT_LOAD for Nebula globals and heap"
  exit 1
fi
if readelf -l "$OUTPUT_ELF" | grep -q "TLS"; then
  echo "NML demo ELF must not require unsupported PT_TLS"
  exit 1
fi
if [ -n "$(nm -u "$OUTPUT_ELF")" ]; then
  echo "NML demo ELF contains unresolved symbols"
  nm -u "$OUTPUT_ELF"
  exit 1
fi
echo "NML_DEMO_ELF_OK"
