# Estado do projeto ZenithOS

## Estado atual

- Fases 0 e 1: concluídas documentalmente.
- Fase 2 — Ambiente de desenvolvimento: implementada e validada pela CI.
- Fase 3 — Base de baixo nível: implementada e validada pela CI.
- Fase 4 — ZBL: implementada e validada com boot real do kernel em QEMU/OVMF.
- Fase 5 — Inicialização do kernel: implementada e validada pela CI, incluindo boot QEMU/OVMF.
- Fase 6 — Interrupções e exceções: IDT com 256 vetores e stubs, PIC/PIT, #BP, IRQ0, tratamento de espúrias e panic para vetores não implementados; validada em build, CTest, QEMU/OVMF e GDB.
- Fase 7 — Memória física: PMM buddy até 64 GiB, reservas, validação de ownership, spinlock single-core e teste de exaustão/recuperação; validada em build, CTest, QEMU/OVMF e GDB.
- Fase 8 — Memória virtual: VMM x86_64 de quatro níveis, isolamento de raízes, ownership de page tables, rollback de alocação, permissões W^X, TLB local e spinlock single-core; validada em build, CTest, QEMU/OVMF e GDB.
- Fase 9 — Memória do kernel: heap de 2 MiB integrado e validado em build, 7 testes CTest, QEMU/OVMF e GDB (run #235).
- Fase 10 — Núcleo de execução: concluída e validada em build, 8 testes CTest, QEMU/OVMF e GDB (workflow #257).
- Fase 11 — Drivers e hardware: ZDF, enumeração PCI e UART 16550 concluídos e validados em build, 10 testes CTest, QEMU/OVMF e GDB (workflow #276).
- Fase 12 — Sistema de arquivos: VFS, contrato de bloco e ZenithFS v1 concluídos e validados em build, 12 testes CTest, QEMU/OVMF e GDB (workflow #304).
- Fase 13 — Entrada e saída: API genérica de dispositivos, handles, read/write/poll/control e integração UART serial0 concluídas e validadas em build, 13 testes CTest, QEMU/OVMF e GDB (workflow #323, run ID 46980749852).
- Fase 14 — Segurança: principals, ACLs, capabilities e autorização aplicada a handles de I/O concluídos e validados em build, 14 testes CTest, QEMU/OVMF e GDB (workflow #347, run ID 46982777805).
- Fase 15 — Syscalls: ABI x86_64 v1.0 via int 0x80, despacho, validação CPL0 e integração com scheduler/temporizador implementados e validados em build, 15 testes CTest, QEMU/OVMF e GDB (workflow #352, run ID 46984954998).
- Fase 16 — Ambiente de usuário: concluída e validada em build, 16 testes CTest, QEMU/OVMF e GDB (workflow #364, run ID 46999374693).
- Fase 17 — Interface do sistema: Zeus serial COM1 integrado ao boot; prompt, edição de linha, dez comandos nativos e ciclo logout/nova sessão implementados; smoke test QEMU aprovado em build, CTest, QEMU/OVMF e GDB (workflow #382).\n- Fase 18 — Recursos avançados: fundações de parsing Ethernet/IPv4/UDP, buffer PCM, descritores USB, validação ACPI RSDP/SDT/MADT e topologia SMP implementadas; build, CTest, boot QEMU/OVMF e GDB aprovados (workflow #383). Fase ainda incompleta: drivers de NIC, xHCI, áudio, ACPI power, AP startup e scheduler multicore pendentes.
- Versão: 0.0.1.
- Plataforma: x86_64 / UEFI.
- Linguagens: C++20 e Assembly x86_64.
- Kernel: monolítico modular.

- Evidência da Fase 16: [workflow #364](https://github.com/korczaktech/ZenithOS/actions/runs/46999374693).

## Estado por área

| Área | Estado | Evidência / próximo passo |
|---|---|---|
| Fundação | Concluída | docs/PHASE-0.md |
| Arquitetura | Concluída documentalmente | docs/PHASE-1.md |
| ABI x86_64 e tipos fundamentais | Implementada e testada | include/zenith e kernel/tests/abi |
| Toolchain C++20/NASM/LLVM | Build validado em CI | CMakeLists.txt |
| Kernel ELF64 higher-half | Inicializado via ZBL em QEMU/OVMF | kernel/core/kernel.cpp e scripts/uefi-smoke.sh |
| ZBL UEFI / ELF64 loader | Implementado e testado | boot/zbl e docs/PHASE-4.md |
| ZenithBootInfo v1 | Entregue em RDI e validado no entry do kernel | include/zenith/abi/boot_info.hpp e kernel/core/kernel.cpp |
| Entry point e stack | Implementados | kernel/arch/x86_64/boot/entry.asm |
| BSS, dados e estado inicial de CPU | Implementados e verificados no boot | linker/x86_64.ld e kernel/core/kernel.cpp |
| Runtime C++ mínimo | Implementado e validado em QEMU/OVMF | kernel/runtime/memory.cpp e arrays init |
| Runtime de memória | Teste host-side integrado ao CTest | kernel/tests/core/runtime_test.cpp |
| IDT, stubs e handlers | Implementados e validados | docs/PHASE-6.md e kernel/arch/x86_64/interrupts |
| PMM buddy | Implementado e validado | include/zenith/mm/physical.hpp, kernel/mm/physical.cpp e kernel/tests/mm/physical_test.cpp |
| VMM | Implementado e validado | include/zenith/mm/virtual.hpp, kernel/mm/virtual.cpp e kernel/tests/mm/virtual_test.cpp |
| Heap do kernel | Implementado e validado (2 MiB, canários, realloc e coalescência) | include/zenith/mm/heap.hpp, kernel/mm/heap.cpp e kernel/tests/mm/heap_test.cpp |
| Threads e scheduler | Implementados e validados em CI/QEMU | include/zenith/kernel/scheduler.hpp, kernel/scheduler/scheduler.cpp e kernel/tests/scheduler |
| Troca de contexto | Integrada ao frame long-mode completo (RSP/SS), IRQ0, int 0x30, alternância CR3 e contextos Ring 3; validada em QEMU/OVMF na Fase 16 | include/zenith/arch/x86_64/context.hpp e kernel/arch/x86_64/interrupts |
| Spinlock | Implementado para single-core com IRQ local desabilitada | include/zenith/kernel/spinlock.hpp |
| QEMU/OVMF | Smoke test inclui execução ELF64 em Ring 3, syscalls de usuário e isolamento de UD2; workflow #364 aprovado | scripts/uefi-smoke.sh |
| GDB remoto | Smoke test de conexão e símbolos aprovado | scripts/gdb-smoke.sh |
| Workflow de CI | Fase 16 validada: build, 16 testes CTest, boot QEMU/OVMF com Ring 3 e GDB (workflow #364, run ID 46999374693) | .github/workflows/build.yml |
| ZDF | Implementado e validado em CI/QEMU | include/zenith/drivers/device.hpp e kernel/drivers/core/framework.cpp |
| PCI x86_64 | Implementado e validado em CI/QEMU | include/zenith/arch/x86_64/pci.hpp e kernel/arch/x86_64/pci.cpp |
| UART 16550 COM1 | Implementado e validado em CI/QEMU | include/zenith/drivers/serial.hpp e kernel/drivers/serial/uart16550.cpp |
| I/O genérico | Implementado e validado: registry, handles, ACL por principal, read/write/poll/control e estatísticas | include/zenith/io/io.hpp e kernel/io/io.cpp |
| Segurança | Implementada e validada: principals, níveis de privilégio, ACL owner/group/other, capabilities e prevenção de elevação | include/zenith/security/security.hpp e kernel/security/security.cpp |
| Syscalls | ABI v1.1 via int 0x80, gate DPL3 condicionado a processo válido, GetThreadId/GetUptimeTicks/Yield/GetAbiVersion/Exit/GetProcessId; validada em QEMU/OVMF e CTest | include/zenith/syscall/syscall.hpp e kernel/syscall/syscall.cpp |
| Autorização de dispositivos | ACL aplicada em open_as e revalidada em read/write/control/poll | include/zenith/io/io.hpp e kernel/io/io.cpp |
| Fundamentos de rede | Parsers Ethernet/IPv4/UDP implementados e testados; sem driver NIC ou TCP | include/zenith/network/packet.hpp e kernel/network/packet.cpp |\n| Fundamentos de áudio | Buffer circular PCM implementado e testado; sem controlador físico | include/zenith/audio/pcm.hpp e kernel/audio/pcm.cpp |\n| Fundamentos USB | Caminhador e validador de descritores implementados e testados; sem xHCI/transferências | include/zenith/usb/descriptors.hpp e kernel/usb/descriptors.cpp |\n| Fundamentos ACPI | RSDP/SDT/MADT validados e processadores/IOAPIC lidos; sem operações de energia | include/zenith/power/acpi.hpp e kernel/power/acpi.cpp |\n| Topologia SMP | Registro e máquina de estados de CPUs implementados; sem INIT/SIPI ou scheduler multicore | include/zenith/smp/topology.hpp e kernel/smp/topology.cpp |\n| Outros drivers (USB, armazenamento, rede, gráficos) | Em desenvolvimento / planejados | xHCI, NIC, áudio, AHCI/NVMe e gráficos |
| Interface de bloco | Implementada e testada; backend físico ainda não disponível | include/zenith/storage/block.hpp |
| VFS | Implementado e validado: mounts, paths, handles, read/write/seek/stat/create/remove/readdir | include/zenith/filesystem/vfs.hpp e kernel/filesystem/vfs/vfs.cpp |
| ZenithFS v1 | Implementado e validado: metadados redundantes, CRC32, copy-on-write e recuperação de geração | include/zenith/filesystem/zenithfs.hpp e kernel/filesystem/zenithfs/zenithfs.cpp |
| Drivers físicos de armazenamento | Planejados | AHCI, NVMe, virtio-blk e USB mass storage |
| ZIPC / ZSF | Planejados | fases posteriores |
| GDT e TSS | GDT própria, TSS x86_64, seletor TSS e RSP0 por thread implementados e validados em QEMU/OVMF | kernel/arch/x86_64/interrupts/interrupts.cpp e interrupts.asm |
| Processos | Até 8 processos, principal User por processo, estados e reap de memória/principal implementados e validados em QEMU/OVMF | include/zenith/process/process.hpp e kernel/process/process.cpp |
| Carregador de usuário | Parser ELF64 ET_EXEC estático, validação de segmentos e mapeamento W^X; validado em CTest e QEMU/OVMF; sem linker dinâmico | include/zenith/process/elf.hpp e kernel/process/elf.cpp |
| Biblioteca de syscalls de usuário | Wrappers freestanding para syscalls ABI v1.1; compilação validada em CI | include/zenith/user/syscall.hpp |
| User space | GDT/TSS, processos, carregador ELF64 estático, memória isolada, Ring 3, syscalls CPL3 e wrappers mínimos; fase 16 validada em CI | docs/PHASE-16.md e kernel/process |
| Zeus / interface do sistema | Implementado e validado em CI (workflow #382) | kernel/core/kernel.cpp, scripts/uefi-smoke.sh e docs/PHASE-17.md; shell COM1 em Ring 0, sessão local única, sem desktop |

| Fase 18 / recursos avançados | Parcial; fundações integradas e validadas em CI (workflow #383), mas sem drivers físicos nem recursos completos | docs/PHASE-18.md e kernel/{network,audio,usb,power,smp} |\n\n## Classificação

- **Planejado:** requisito documentado, sem implementação funcional.
- **Em desenvolvimento:** código sendo produzido, sem aceitação completa.
- **Experimental:** executável, mas com testes ou compatibilidade limitados.
- **Implementado:** integrado e com testes definidos aprovados.
- **Bloqueado:** depende de decisão, recurso ou correção.

## Critérios permanentes

1. Build reproduzível.
2. Testes automatizados por subsistema.
3. Testes de integração em QEMU.
4. Testes em hardware antes de declarar suporte.
5. Revisão de segurança em código privilegiado.
6. Registro de falhas conhecidas.
7. Documentação sincronizada com comportamento real.
8. Nenhuma alegação de suporte sem evidência.
