# Toolchain e ambiente de desenvolvimento

**Estado:** configurada na Fase 2.  
**Plataforma de referência:** Ubuntu 24.04 x86_64.  
**Linguagens:** C++20 e Assembly x86_64 (NASM).

## Ferramentas e versões mínimas

| Ferramenta | Mínimo | Uso |
|---|---:|---|
| Clang/Clang++ | 18 | C++ |
| LLD | 18 | ELF e PE/COFF |
| NASM | 2.16 | Assembly |
| CMake | 3.25 | build |
| Ninja | 1.11 | build |
| QEMU | 8.0 | emulação |
| OVMF | pacote Ubuntu 24.04 | firmware UEFI |
| GDB | 13 | depuração |
| Python | 3.10 | validação |

A CI instala clang, lld, nasm, cmake, ninja-build, qemu-system-x86, ovmf, gdb, dosfstools, mtools e python3. O script scripts/toolchain-info.sh registra versões efetivas.

## Alvos

- Kernel: x86_64-unknown-elf, C++20 freestanding, ELF64 ET_EXEC.
- UEFI: x86_64-pc-windows-msvc, C++20 freestanding, PE32+ EFI Application.
- Assembly: NASM -f elf64.
- Linker kernel: ld.lld.
- Linker UEFI: lld-link.

## Build

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure

Artefatos: build/zenith.elf, build/BOOTX64.EFI e build/zenith.map.

## Emulação e depuração

scripts/uefi-smoke.sh build cria ESP FAT32, inicia OVMF no QEMU e valida a execução da aplicação EFI por marcador serial. O kernel ainda não é iniciado nesta fase.

scripts/gdb-smoke.sh build valida GDB remoto do QEMU e resolução dos símbolos do kernel. Depuração de instruções do kernel em execução depende do handoff do ZBL.

## Regras freestanding

O kernel não pode depender de libc, libstdc++, CRT hospedado, exceções, RTTI, stack protector ou red zone. O runtime necessário será implementado explicitamente conforme a necessidade surgir. O bootloader usa ABI Microsoft x64; o kernel usa System V AMD64.
