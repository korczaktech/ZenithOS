# Arquitetura geral do ZenithOS

**Estado:** arquitetura geral e contratos críticos definidos na Fase 1.  
**Plataforma:** x86_64 + UEFI.  
**Kernel:** monolítico modular.  
**Implementação:** C++20 e Assembly x86_64.

## 1. Visão em camadas

```text
                  Aplicações Ring 3
                         |
              Bibliotecas de user space
                         |
                Syscall ABI v1.0 / int 0x80
                         |
+------------------------------------------------------+
|                    ZENITH KERNEL                     |
|                                                      |
| Processos / Threads / Scheduler / Sincronização      |
| Memória física / virtual / proteção                  |
| Exceções / interrupções / timers                     |
| VFS / ZenithFS / I/O / ZIPC / ZSF                    |
| ZDF / drivers / gerenciamento de dispositivos        |
+---------------------------+--------------------------+
                            |
                   HAL / x86_64 arch
                            |
                      Hardware PC
```

O ZBL executa antes do kernel e encerra sua participação após o handoff. Ele não é um serviço residente.

## 2. Componentes e fronteiras

- **ZBL — Zenith Boot Loader:** aplicação UEFI PE32+; valida e carrega o ELF64, prepara memória e CPU e transfere controle pelo ZBP.
- **ZK — Zenith Kernel:** núcleo monolítico modular em Ring 0.
- **HAL:** interfaces para CPU, controladores, timers, barramentos, MMIO e DMA.
- **ZDF:** descoberta, ciclo de vida, recursos e integração dos drivers.
- **VFS:** interface genérica de arquivos, mounts e descritores.
- **ZenithFS:** implementação de filesystem nativo sobre VFS e dispositivos de bloco.
- **ZIPC:** mensagens, eventos e memória compartilhada explícita entre processos.
- **ZSF:** identidade, capabilities, permissões e auditoria.
- **Zeus:** terminal de usuário, não parte do kernel.

## 3. Documentos normativos

| Documento | Define |
|---|---|
| [BOOT-PROTOCOL.md](BOOT-PROTOCOL.md) | ELF, ZenithBootInfo, estado da CPU e handoff |
| [MEMORY-ARCHITECTURE.md](MEMORY-ARCHITECTURE.md) | mapa virtual/físico, PMM, VMM e permissões |
| [CPU-ABI.md](CPU-ABI.md) | ABI UEFI, ABI kernel, syscalls e context switch |
| [INTERRUPTS.md](INTERRUPTS.md) | IDT, exceções, APIC, vetores e IPI |
| [SUBSYSTEM-CONTRACTS.md](SUBSYSTEM-CONTRACTS.md) | HAL, ZDF, VFS, ZenithFS, ZIPC e scheduler |
| [DRIVER-FRAMEWORK.md](DRIVER-FRAMEWORK.md) | Modelo de dispositivos e ciclo de vida ZDF |
| [PCI.md](PCI.md) | Enumeração PCI x86_64 e limites de suporte |
| [VFS.md](VFS.md) | Mounts, paths, handles e contrato de operações de arquivos |
| [ZENITHFS-FORMAT.md](ZENITHFS-FORMAT.md) | Layout em disco, CRC32, commit e recuperação ZenithFS v1 |
| [IO-SUBSYSTEM.md](IO-SUBSYSTEM.md) | Registro de dispositivos, handles, read/write/poll/control e integração serial |
| [SECURITY-AND-ERRORS.md](SECURITY-AND-ERRORS.md) | Ring 0/3, proteção, erros, panic e logging |
| [DECISIONS.md](DECISIONS.md) | registro de decisões arquiteturais |
| [../PHASE-1.md](../PHASE-1.md) | escopo e critérios de conclusão da Fase 1 |

## 4. Fluxo de inicialização

1. Firmware UEFI inicia o ZBL.
2. ZBL valida plataforma e kernel ELF64 ET_EXEC estático.
3. ZBL aloca backing pages e mapeia segmentos em seus endereços virtuais higher-half.
4. ZBL coleta mapa de memória e informações de plataforma.
5. ZBL prepara stack, BootInfo e page tables de quatro níveis.
6. ZBL chama ExitBootServices com o mapa final.
7. ZBL ativa as page tables e salta para `_start`.
8. Kernel valida e copia BootInfo, inicializa seu ambiente e remove o identity map temporário.

O contrato completo está em [BOOT-PROTOCOL.md](BOOT-PROTOCOL.md).

## 5. Memória e CPU

A primeira plataforma usa 48-bit canonical addressing, paginação de quatro níveis e páginas base de 4 KiB. O kernel é ligado na região higher-half; o ZBL escolhe backing pages físicos livres. NX, W^X e CR0.WP fazem parte do contrato. Páginas grandes e recursos adicionais de CPU são opcionais.

O kernel usa ABI System V AMD64. O ZBL respeita ABI Microsoft x64 ao chamar serviços UEFI. A ABI de syscalls v1.0 usa `int 0x80`; a entrada de Ring 3 permanece bloqueada até a infraestrutura de processos da Fase 16.

## 6. Execução e drivers

O kernel executa em Ring 0. Processos futuros executam em Ring 3, cada um com espaço de endereço próprio. O scheduler será preemptivo, organizado por prioridade e round-robin dentro de cada fila. Drivers iniciais são kernel-space e integrados pelo ZDF. IPC por mensagens é o padrão; shared memory requer autorização explícita.

## 7. Organização do repositório

| Diretório | Responsabilidade |
|---|---|
| `boot/zbl/` | implementação e testes do ZBL |
| `kernel/` | núcleo e subsistemas genéricos |
| `kernel/arch/x86_64/` | ABI, CPU, boot, contexto e interrupções específicas |
| `platforms/x86_64/` | suporte e configuração da plataforma |
| `drivers/` | ZDF e drivers |
| `filesystem/` | VFS e filesystems |
| `ipc/` | ZIPC |
| `security/` | ZSF |
| `network/`, `power/` | rede e energia |
| `services/` | serviços de sistema em user space quando possível |
| `runtime/`, `libraries/`, `sdk/` | runtime e APIs para programas |
| `applications/`, `desktop/`, `graphics/`, `ui/` | ambiente de usuário |
| `tests/`, `benchmarks/` | validação e medições |
| `tools/`, `configuration/`, `packaging/` | ferramentas, configuração e imagens |
| `docs/` | especificações e documentação |

A árvore representa organização planejada. Pastas e documentos não comprovam implementação.
