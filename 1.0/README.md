# ZenithOS

Sistema operacional independente desenvolvido pela Korczak Technologies.

O ZenithOS está em fase de arquitetura e fundação. Este repositório contém a documentação de projeto e a estrutura inicial; a existência de diretórios ou especificações não significa que seus componentes estejam implementados.

## Estado atual

- Fase concluída: 0 — Fundação e definição do projeto.
- Fase atual: 1 — Arquitetura geral.
- Versão do projeto: 0.0.1 (identificador inicial do repositório, não uma versão operacional).
- Arquitetura inicial: x86_64.
- Firmware de inicialização: UEFI.
- Linguagens de implementação: C++20 e Assembly x86_64.
- Formato do kernel: ELF64.
- Modelo do kernel: monolítico modular.
- Emulador de referência: QEMU.

## Objetivo

Construir um sistema operacional próprio, inicializável diretamente em hardware compatível, com kernel, gerenciamento de memória e execução, drivers, sistema de arquivos, segurança, serviços e ambiente de usuário próprios.

## Arquitetura principal

- **ZBL — Zenith Boot Loader:** aplicação UEFI responsável por preparar e carregar o kernel.
- **ZK — Zenith Kernel:** núcleo monolítico modular.
- **HAL — Hardware Abstraction Layer:** separação entre interfaces genéricas e particularidades da plataforma.
- **ZDF — Zenith Driver Framework:** estrutura de gerenciamento de drivers.
- **ZenithFS:** sistema de arquivos nativo.
- **ZIPC — Zenith Interprocess Communication:** comunicação entre processos.
- **ZSF — Zenith Security Framework:** políticas e mecanismos de segurança.
- **Zeus:** terminal do sistema.

## Decisões técnicas iniciais

O alvo inicial é x86_64 com firmware UEFI. O ZBL será carregado pelo firmware como aplicação UEFI PE32+. O kernel será carregado como ELF64 e receberá uma estrutura de informações de inicialização definida pelo projeto.

C++20 será a linguagem principal para os componentes de sistema. Assembly x86_64 será restrito às partes que exigem controle direto da CPU, como entrada inicial, interrupções, troca de contexto e operações privilegiadas. O código de baixo nível será freestanding e não dependerá de um sistema operacional hospedeiro durante a execução.

A toolchain de referência será baseada em Clang/LLVM, NASM, LLD, CMake, Ninja, QEMU e GDB. As versões exatas e os comandos reproduzíveis serão fechados na Fase 2.

## Estrutura

Todo o conteúdo versionado do projeto fica em `1.0/`. A estrutura é organizada por subsistema: `boot/`, `kernel/`, `platforms/`, `drivers/`, `filesystem/`, `security/`, `network/`, `tests/`, `tools/` e `docs/`, entre outros.

## Documentação de fundação

- [Definição da Fase 0](docs/PHASE-0.md)
- [Arquitetura geral](docs/architecture/ARCHITECTURE.md)
- [Toolchain e ambiente](docs/development/TOOLCHAIN.md)
- [Roadmap](docs/roadmap/ROADMAP.md)
- [Estado e critérios de qualidade](docs/PROJECT-STATUS.md)

## Estado de implementação

Cada recurso deve ser classificado como **Planejado**, **Em desenvolvimento**, **Experimental** ou **Implementado**. Um recurso só poderá ser marcado como implementado quando o código estiver integrado e os testes correspondentes passarem.

A meta do projeto é alcançar estabilidade e não manter erros conhecidos nos cenários oficialmente suportados. Ausência absoluta de erros não pode ser garantida; por isso, testes, revisão e documentação de limitações são requisitos permanentes.

## Escopo fora da primeira plataforma

A primeira versão não terá como requisito inicial suporte a BIOS legado, ARM64, execução de binários de outros sistemas operacionais ou compatibilidade universal com dispositivos. Essas possibilidades só entram no escopo após a base x86_64 estar funcional e testada.

---

**ZenithOS — sistema operacional independente da Korczak Technologies.**
