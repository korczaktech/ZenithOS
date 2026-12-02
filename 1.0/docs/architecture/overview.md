# Visão geral da arquitetura

A arquitetura normativa está documentada em [ARCHITECTURE.md](ARCHITECTURE.md) e nos contratos específicos de [BOOT](BOOT-PROTOCOL.md), [memória](MEMORY-ARCHITECTURE.md), [CPU/ABI](CPU-ABI.md), [interrupções](INTERRUPTS.md), [subsistemas](SUBSYSTEM-CONTRACTS.md) e [segurança](SECURITY-AND-ERRORS.md).

## Plataforma

- x86_64, firmware UEFI.
- ZBL como aplicação UEFI PE32+.
- Kernel ELF64 ET_EXEC estático, higher-half.
- C++20 e Assembly x86_64.
- Kernel monolítico modular.
- Ring 0 para kernel e drivers iniciais; Ring 3 para processos de usuário.
- QEMU como ambiente inicial de validação.

## Componentes

ZBL, Zenith Kernel, HAL, ZDF, VFS, ZenithFS, ZIPC, ZSF, serviços e ambiente de usuário.

## Princípios

Implementar componentes próprios quando houver benefício técnico. Interfaces de hardware e protocolos devem respeitar suas especificações. Desempenho e segurança são demonstrados por testes, não presumidos.

## Linguagens

A linguagem de implementação atual é C++20, com Assembly x86_64 para operações específicas de CPU. Documentos antigos que mencionem Nebula são históricos e não definem a arquitetura atual.
