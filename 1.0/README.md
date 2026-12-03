# ZenithOS

Sistema operacional independente desenvolvido pela Korczak Technologies.

As Fases 0 e 1 definiram a fundação e os contratos arquiteturais. A Fase 2 estabeleceu a toolchain C++20/NASM e a geração dos artefatos. A Fase 3 implementou a base de baixo nível e os contratos ABI. A Fase 4 implementou o Zenith Boot Loader (ZBL), que carrega o kernel ELF64 e transfere o controle ao kernel. A Fase 5 prepara o entry point, a stack, o estado inicial da CPU, a BSS e o runtime mínimo C++. A Fase 6 adiciona IDT, handlers de exceção, PIC 8259 e temporizador PIT. A Fase 7 integra o PMM buddy, que gerencia frames físicos de 4 KiB e blocos contíguos por ordens. A Fase 8 adiciona o VMM x86_64, com espaços de endereço, tabelas de quatro níveis, mapeamentos, permissões e tradução de endereços. A Fase 9 introduz o heap do kernel com alocação alinhada, divisão/coalescência, realloc, canários e estatísticas. A Fase 10 integra kernel threads, scheduler round-robin, troca de contexto por interrupção, yield voluntário, preempção pelo PIT e spinlock IRQ-safe; validada em build, 8 testes CTest, QEMU/OVMF e GDB. A Fase 12 implementa o contrato de bloco, VFS e ZenithFS v1 com metadados redundantes, CRC32, copy-on-write e recuperação após falhas; validada em build, 12 testes CTest, QEMU/OVMF e GDB. A Fase 13 adiciona uma API genérica de I/O com registro de dispositivos, handles, permissões, read/write/poll/control e integração com a UART 16550; validada em build, 13 testes CTest, QEMU/OVMF e GDB. A Fase 14 implementa principals, privilégios, ACLs owner/group/other e capabilities, aplicando autorização aos handles de I/O; validada em build, 14 testes CTest, QEMU/OVMF e GDB. A Fase 15 implementa a ABI de syscalls x86_64 v1.0 via int 0x80. A Fase 16 adiciona GDT/TSS, stacks RSP0 por thread, processos isolados, carregador ELF64 estático, execução Ring 3, syscalls CPL3 v1.1 e wrappers mínimos de usuário; validada em build, 16 testes CTest, QEMU/OVMF e GDB. A Fase 17 integra o shell Zeus serial COM1, com prompt, edição de linha, dez comandos nativos e ciclo de sessão local; o smoke test QEMU envia comandos reais e valida as respostas, e o workflow #382 aprovou build, CTest, boot QEMU/OVMF e GDB. A Fase 18 iniciou as fundações de rede, áudio, USB, ACPI e topologia SMP; os drivers e a integração de hardware continuam pendentes.

## Estado atual

- Fases 0 e 1: concluídas documentalmente.
- Fase 2: implementada e validada pela CI.
- Fase 3: implementada e validada pela CI.
- Fase 4: ZBL implementado; boot real do kernel e validação do BootInfo aprovados em QEMU/OVMF.
- Fase 5: inicialização do kernel implementada e validada pela CI em QEMU/OVMF.
- Fase 6: interrupções e exceções implementadas e validadas em CI/QEMU.
- Fase 7: PMM buddy implementado e validado em CI/QEMU.
- Fase 8: VMM x86_64 implementado e validado com 6 testes CTest, QEMU/OVMF e GDB.
- Fase 9: heap de 2 MiB implementado e validado com 7 testes CTest, QEMU/OVMF e GDB.
- Fase 10: concluída e validada em CI (8 testes CTest, QEMU/OVMF e GDB).
- Fase 11: concluída e validada em CI (10 testes CTest, QEMU/OVMF e GDB).
- Fase 12: concluída e validada em CI (12 testes CTest, QEMU/OVMF e GDB).
- Fase 13: concluída e validada em CI (13 testes CTest, QEMU/OVMF e GDB).
- Fase 14: concluída e validada em CI (14 testes CTest, QEMU/OVMF e GDB).
- Evidência da Fase 10: [workflow #257](https://github.com/korczaktech/ZenithOS/actions/runs/46968802841).
- Evidência da Fase 11: [workflow #276](https://github.com/korczaktech/ZenithOS/actions/runs/46976653329).
- Evidência da Fase 12: [workflow #304](https://github.com/korczaktech/ZenithOS/actions/runs/46979173867).
- Evidência da Fase 13: [workflow #323](https://github.com/korczaktech/ZenithOS/actions/runs/46980749852).
- Evidência da Fase 14: [workflow #347](https://github.com/korczaktech/ZenithOS/actions/runs/46982777805).
- Fase 15: concluída e validada em CI (15 testes CTest, QEMU/OVMF e GDB).
- Evidência da Fase 15: [workflow #351](https://github.com/korczaktech/ZenithOS/actions/runs/46984685760).
- Fase 16: concluída e validada em CI (16 testes CTest, QEMU/OVMF com execução Ring 3 e GDB).
- Evidência da Fase 16: [workflow #364](https://github.com/korczaktech/ZenithOS/actions/runs/46999374693).
- Fase 17: concluída e validada em CI (workflow #382, build, CTest, QEMU/OVMF e GDB).\n- Fase 18: em desenvolvimento; fundações de parsing Ethernet/IPv4/UDP, PCM, descritores USB, ACPI MADT e topologia SMP implementadas e validadas em CI (workflow #383). Drivers físicos e integração completa permanecem pendentes.
- Plataforma: x86_64 / UEFI.
- Linguagens: C++20 e Assembly x86_64.
- Kernel: ELF64 ET_EXEC estático, higher-half.
- Bootloader: aplicação UEFI PE32+.

## Build rápido

No Ubuntu 24.04 com a toolchain documentada, execute a partir da raiz do repositório:

    cd 1.0
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel
    ctest --test-dir build --output-on-failure

O teste completo de boot usa QEMU/OVMF:

    bash scripts/uefi-smoke.sh build

Consulte docs/PHASE-2.md, docs/PHASE-3.md, docs/PHASE-4.md, docs/PHASE-5.md e docs/development/TOOLCHAIN.md para instalação, execução, testes e limitações.

## Arquitetura

- **ZBL:** bootloader UEFI que carrega o kernel conforme Zenith Boot Protocol (ZBP).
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
- [Fase 4 — Zenith Boot Loader](docs/PHASE-4.md)
- [Fase 5 — Inicialização do kernel](docs/PHASE-5.md)
- [Fase 6 — Interrupções e exceções](docs/PHASE-6.md)
- [Fase 7 — Gerenciamento de memória física](docs/PHASE-7.md)
- [Fase 8 — Gerenciamento de memória virtual](docs/PHASE-8.md)
- [Fase 9 — Memória do kernel](docs/PHASE-9.md)
- [Fase 10 — Núcleo de execução](docs/PHASE-10.md)
- [Fase 11 — Drivers e hardware](docs/PHASE-11.md)
- [Fase 12 — Sistema de arquivos](docs/PHASE-12.md)
- [Fase 13 — Entrada e saída](docs/PHASE-13.md)
- [Fase 14 — Segurança e permissões](docs/PHASE-14.md)
- [Fase 15 — Sistema de chamadas](docs/PHASE-15.md)
- [Fase 16 — Ambiente de usuário](docs/PHASE-16.md)
- [Fase 17 — Interface do sistema](docs/PHASE-17.md)\n- [Fase 18 — Recursos avançados](docs/PHASE-18.md)
- [Arquitetura](docs/architecture/ARCHITECTURE.md)
- [Protocolo de boot](docs/architecture/BOOT-PROTOCOL.md)
- [Memória](docs/architecture/MEMORY-ARCHITECTURE.md)
- [CPU e ABI](docs/architecture/CPU-ABI.md)
- [ZDF — Framework de drivers](docs/architecture/DRIVER-FRAMEWORK.md)
- [Barramento PCI](docs/architecture/PCI.md)
- [VFS](docs/architecture/VFS.md)
- [Formato ZenithFS v1](docs/architecture/ZENITHFS-FORMAT.md)
- [Subsistema genérico de I/O](docs/architecture/IO-SUBSYSTEM.md)
- [Segurança e permissões](docs/architecture/SECURITY.md)
- [ABI de syscalls](docs/architecture/SYSCALL-ABI.md)
- [Toolchain](docs/development/TOOLCHAIN.md)
- [Roadmap](docs/roadmap/ROADMAP.md)
- [Estado do projeto](docs/PROJECT-STATUS.md)

## Regras

Diretórios e especificações não contam como implementação. Cada recurso precisa de código integrado, testes aprovados e limitações documentadas. O objetivo é estabilidade nos cenários oficialmente suportados, sem defeitos conhecidos bloqueadores.

**ZenithOS — Korczak Technologies.**
