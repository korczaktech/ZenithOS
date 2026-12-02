# Fase 2 — Ambiente de desenvolvimento

**Estado:** implementada e validada pela CI em Ubuntu 24.04.  
**Plataforma:** x86_64 / UEFI.  
**Linguagens:** C++20 e Assembly x86_64 (NASM).

## Objetivo

Fornecer um ambiente reproduzível para gerar kernel ELF64 freestanding e aplicação UEFI PE32+. O kernel não depende de libc, runtime C++ hospedado ou bibliotecas dinâmicas.

## Toolchain

| Ferramenta | Versão mínima | Função |
|---|---:|---|
| Clang/Clang++ | 18 | C++20 e objetos |
| LLD | 18 | linkedição ELF e PE/COFF |
| NASM | 2.16 | Assembly x86_64 |
| CMake | 3.25 | build |
| Ninja | 1.11 | build |
| QEMU | 8.0 | emulação |
| OVMF | Ubuntu 24.04 | firmware UEFI |
| GDB | 13 | depuração remota |
| Python | 3.10 | validação binária |

O ambiente de referência documentado é Ubuntu 24.04. As versões mínimas são o contrato de compatibilidade; scripts/toolchain-info.sh registra as versões instaladas na máquina de execução.

## Componentes criados

- CMakeLists.txt: build real do repositório.
- kernel/core/kernel.cpp: ponto mínimo C++ freestanding.
- kernel/arch/x86_64/boot/entry.asm: entry point NASM.
- linker/x86_64.ld: ELF ET_EXEC higher-half, com segmentos separados por permissões.
- boot/zbl/: aplicação EFI ZBL, parser ELF64 e handoff x86_64.
- scripts/: diagnóstico, ESP, QEMU/OVMF, GDB e validação ELF/PE.
- ../../.github/workflows/build.yml: pipeline ativo e executado pelo GitHub Actions.

A cadeia UEFI da Fase 2 foi substituída pelo ZBL da Fase 4. O smoke test atual exige o carregamento do kernel ELF e a chegada ao kernel_main.

## Compilação

A partir de 1.0:

    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure

Artefatos: build/zenith.elf, build/BOOTX64.EFI e build/zenith.map.

## Contratos de compilação

Kernel: target x86_64-unknown-elf; C++20; freestanding; sem builtin, PIC/PIE, exceções, RTTI, stack protector, unwind tables ou red zone; sem MMX/SSE; modelo kernel; linkedição estática sem PT_DYNAMIC/PT_INTERP.

UEFI: target x86_64-pc-windows-msvc; ABI Microsoft x64; COFF; lld-link com subsistema EFI_APPLICATION e sem bibliotecas padrão.

As flags de kernel e UEFI são separadas porque os ambientes usam ABIs distintas.

## Testes

- scripts/validate-artifacts.py verifica ELF64 little-endian, ET_EXEC, EM_X86_64, entry point higher-half, PT_LOAD e ausência de PT_DYNAMIC/PT_INTERP; também verifica PE32+ x86_64 com EFI Application subsystem.
- scripts/uefi-smoke.sh cria uma ESP FAT32, inicia OVMF no QEMU por dispositivo USB e exige os marcadores de handoff do ZBL, validação do BootInfo e chegada ao `kernel_main`, além dos autotestes integrados ao bootstrap.
- scripts/gdb-smoke.sh inicia QEMU pausado, conecta GDB remoto e resolve símbolos do kernel.

O teste GDB verifica conexão e resolução de símbolos; isoladamente, não comprova execução correta do kernel. A execução real é comprovada pelo smoke test ZBL → ExitBootServices → `_start` → `kernel_main`. A sequência local é scripts/run-local-validation.sh.

## Integração contínua

O workflow ativo está em ../.github/workflows/build.yml, no caminho padrão reconhecido pelo GitHub Actions. Ele executa em Ubuntu 24.04, instala a toolchain, compila os artefatos, valida ELF/PE, inicia a aplicação UEFI em QEMU/OVMF e verifica a conexão GDB. O workflow é acionado em pushes para main, pull requests e manualmente. A execução de referência foi concluída com sucesso; a aba Actions mantém o histórico das execuções.

## Critérios de aceitação

- [x] Toolchain e versões mínimas documentadas.
- [x] Kernel C++20 freestanding e Assembly NASM configurados.
- [x] Kernel ELF64 higher-half e mapa de linkedição configurados.
- [x] Aplicação UEFI PE32+ configurada.
- [x] Validação automática de formatos ELF e PE implementada.
- [x] Smoke test QEMU/OVMF implementado.
- [x] Smoke test GDB remoto implementado.
- [x] Sequência de validação local automatizada.
- [x] Build e smoke tests executados com sucesso no GitHub Actions.
- [x] Workflow instalado no caminho padrão do GitHub Actions.
- [x] Build, testes CTest, boot ZBL/kernel em QEMU/OVMF e smoke test GDB aprovados no workflow atual.

A validação original desta fase comprovou a cadeia de ferramentas. A pipeline atual evoluiu: além do build e dos testes CTest, executa o ZBL real em OVMF/QEMU, verifica o handoff e os autotestes do kernel e valida a conexão GDB. A evidência atual deve ser consultada no histórico do workflow; o teste GDB continua limitado à conexão e à resolução de símbolos.

## Limites

Não estão implementados: ZBL ELF loader, handoff ZBP, inicialização real do kernel, paginação, PMM, VMM, IDT, drivers ou user space. O código desta fase valida a cadeia de ferramentas, não representa um sistema operacional inicializável.
