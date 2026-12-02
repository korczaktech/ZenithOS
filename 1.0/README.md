# ZenithOS

Sistema operacional independente desenvolvido pela Korczak Technologies.

As Fases 0 e 1 definiram a fundação e os contratos arquiteturais. A Fase 2 implementa a cadeia mínima de compilação C++20/NASM, geração de kernel ELF64 e aplicação UEFI PE32+, validação de formatos e testes automatizados com QEMU/OVMF e GDB. Os testes precisam ser executados em uma máquina com a toolchain instalada.

## Estado atual

- Fases 0 e 1: concluídas documentalmente.
- Fase 2: implementação adicionada; validação local pendente.
- Próxima fase: 3 — Base de baixo nível e ABI.
- Plataforma: x86_64 / UEFI.
- Linguagens: C++20 e Assembly x86_64.
- Kernel de teste: ELF64 ET_EXEC estático, higher-half.
- Aplicação EFI de teste: PE32+.

## Build rápido

No Ubuntu 24.04 com a toolchain documentada, execute a partir da raiz do repositório:

    cd 1.0
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure

Consulte docs/PHASE-2.md e docs/development/TOOLCHAIN.md para instalação, execução QEMU/OVMF, GDB e limitações.

## Arquitetura

- **ZBL:** bootloader UEFI que carregará o kernel conforme ZBP.
- **ZK:** kernel monolítico modular.
- **HAL:** abstração de hardware.
- **ZDF:** framework de drivers.
- **VFS / ZenithFS:** interface e sistema de arquivos.
- **ZIPC:** comunicação entre processos.
- **ZSF:** segurança, permissões e capabilities.
- **Zeus:** terminal de usuário.

## Documentação

- [Fase 0 — Fundação](docs/PHASE-0.md)
- [Fase 1 — Arquitetura geral](docs/PHASE-1.md)
- [Fase 2 — Ambiente de desenvolvimento](docs/PHASE-2.md)
- [Fase 3 — Base de baixo nível](docs/PHASE-3.md)
- [Arquitetura](docs/architecture/ARCHITECTURE.md)
- [Protocolo de boot](docs/architecture/BOOT-PROTOCOL.md)
- [Memória](docs/architecture/MEMORY-ARCHITECTURE.md)
- [CPU e ABI](docs/architecture/CPU-ABI.md)
- [Toolchain](docs/development/TOOLCHAIN.md)
- [Roadmap](docs/roadmap/ROADMAP.md)
- [Estado do projeto](docs/PROJECT-STATUS.md)

## Regras

Diretórios e especificações não contam como implementação. Cada recurso precisa de código integrado, testes aprovados e limitações documentadas. O objetivo é estabilidade nos cenários oficialmente suportados, sem defeitos conhecidos bloqueadores.

**ZenithOS — Korczak Technologies.**
