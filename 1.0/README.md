# ZenithOS

Sistema operacional independente desenvolvido pela Korczak Technologies.

O ZenithOS está em fase de preparação do ambiente de desenvolvimento. As Fases 0 e 1 foram concluídas documentalmente: identidade, escopo, decisões técnicas e contratos arquiteturais estão registrados. Ainda não há kernel ou bootloader funcional declarado.

## Estado atual

- Fases concluídas: 0 — Fundação; 1 — Arquitetura geral.
- Próxima fase: 2 — Ambiente de desenvolvimento.
- Versão registrada: 0.0.1 (identificador inicial do repositório, não versão operacional).
- Arquitetura: x86_64.
- Firmware: UEFI.
- Linguagens: C++20 e Assembly x86_64.
- Kernel: monolítico modular.
- Bootloader: ZBL, UEFI PE32+.
- Kernel: ELF64 ET_EXEC estático, higher-half.
- Emulação e depuração: QEMU e GDB.

## Objetivo

Construir um sistema operacional próprio, inicializável em hardware compatível, com kernel, gerenciamento de memória e execução, drivers, sistema de arquivos, segurança, serviços e ambiente de usuário próprios.

## Arquitetura

- **ZBL:** carrega o kernel e transfere o controle conforme o Zenith Boot Protocol.
- **ZK:** kernel monolítico modular.
- **HAL:** abstração controlada dos recursos de hardware.
- **ZDF:** framework de drivers.
- **VFS / ZenithFS:** interface e sistema de arquivos nativo.
- **ZIPC:** comunicação entre processos.
- **ZSF:** segurança, permissões e capabilities.
- **Zeus:** terminal de usuário.

## Documentação principal

- [Fase 0 — Fundação](docs/PHASE-0.md)
- [Fase 1 — Arquitetura geral](docs/PHASE-1.md)
- [Arquitetura](docs/architecture/ARCHITECTURE.md)
- [Protocolo de boot](docs/architecture/BOOT-PROTOCOL.md)
- [Arquitetura de memória](docs/architecture/MEMORY-ARCHITECTURE.md)
- [CPU e ABI](docs/architecture/CPU-ABI.md)
- [Interrupções](docs/architecture/INTERRUPTS.md)
- [Contratos dos subsistemas](docs/architecture/SUBSYSTEM-CONTRACTS.md)
- [Segurança e erros](docs/architecture/SECURITY-AND-ERRORS.md)
- [Decisões arquiteturais](docs/architecture/DECISIONS.md)
- [Toolchain](docs/development/TOOLCHAIN.md)
- [Roadmap](docs/roadmap/ROADMAP.md)
- [Estado do projeto](docs/PROJECT-STATUS.md)

## Regras de implementação

Um componente não é considerado implementado por possuir diretório ou especificação. Cada recurso deve ter código integrado, testes aprovados e limitações documentadas. Recursos opcionais de CPU/hardware devem ser detectados e não presumidos.

A meta é estabilidade nos cenários oficialmente suportados, sem defeitos conhecidos bloqueadores. Ausência absoluta de erros não pode ser garantida.

## Escopo inicial

A primeira plataforma é PC x86_64 com UEFI. BIOS legado, ARM64, compatibilidade binária com outros sistemas e suporte universal a dispositivos não fazem parte do primeiro alvo.

---

**ZenithOS — sistema operacional independente da Korczak Technologies.**
