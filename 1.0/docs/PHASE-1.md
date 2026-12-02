# Fase 1 — Arquitetura geral

**Status:** concluída documentalmente  
**Fase seguinte:** Fase 2 — Ambiente de desenvolvimento  
**Plataforma de referência:** x86_64, UEFI, PC compatível  
**Linguagens:** C++20 e Assembly x86_64  
**Kernel:** monolítico modular

## Objetivo

Definir os contratos entre o firmware, ZBL, kernel e subsistemas antes da implementação. Esta fase estabelece fluxo de inicialização, formato do kernel, ABI, mapa de memória, tratamento de interrupções, modelo de execução, interfaces internas, segurança e critérios de integração.

Nenhum componente é declarado implementado por esta documentação.

## Decisões arquiteturais fechadas

1. O firmware inicial é UEFI x86_64.
2. O ZBL é uma aplicação UEFI PE32+ e usa a ABI UEFI x64 (Microsoft x64).
3. O kernel é ELF64 little-endian, máquina EM_X86_64, tipo ET_EXEC estático, sem interpretador ou dependências dinâmicas.
4. O ZBL carrega segmentos ELF em páginas físicas alocadas por UEFI e mapeia cada segmento no endereço virtual definido por p_vaddr. p_paddr não é usado para escolher a localização física.
5. O kernel inicia no higher half, com paginação x86_64 de quatro níveis e páginas de 4 KiB.
6. O ZBL constrói as tabelas de páginas finais, mantém um mapeamento de identidade temporário mínimo para concluir a transferência e entrega o controle com paginação habilitada.
7. O contrato de entrada do kernel usa a ABI System V AMD64: RDI contém o ponteiro para ZenithBootInfo v1.
8. O kernel remove o mapeamento temporário de identidade durante sua inicialização inicial.
9. Serviços UEFI Boot Services deixam de ser utilizáveis após ExitBootServices. Serviços UEFI Runtime Services não fazem parte da primeira versão.
10. O kernel é monolítico modular: drivers e subsistemas iniciais executam em Ring 0, mas usam interfaces internas definidas.
11. Processos e aplicações futuros executam em Ring 3, com espaços de endereço isolados.
12. A comunicação entre processos usa mensagens como mecanismo principal; memória compartilhada exige concessão explícita.
13. O modelo de driver inicial é kernel-space, com possibilidade de drivers em user space apenas em uma evolução posterior.

## Documentos normativos desta fase

- [Arquitetura principal](architecture/ARCHITECTURE.md)
- [Protocolo de boot e handoff](architecture/BOOT-PROTOCOL.md)
- [Arquitetura de memória](architecture/MEMORY-ARCHITECTURE.md)
- [ABI e convenções de CPU](architecture/CPU-ABI.md)
- [Interrupções e exceções](architecture/INTERRUPTS.md)
- [Contratos dos subsistemas](architecture/SUBSYSTEM-CONTRACTS.md)
- [Segurança, erros e diagnóstico](architecture/SECURITY-AND-ERRORS.md)
- [Decisões arquiteturais](architecture/DECISIONS.md)

## Critérios de aceitação

- [x] Limites entre firmware, ZBL, kernel e user space definidos.
- [x] Formato ELF e regras de carregamento definidos.
- [x] Contrato de handoff com versão, magic, campos e ownership especificados.
- [x] Estado da CPU e convenção de chamada de entrada especificados.
- [x] Estratégia de paginação e regiões virtuais definidas.
- [x] Tipos de memória e regras de reclaim especificados.
- [x] Modelo de interrupções, vetores e EOI definido.
- [x] Modelo de processos, threads, escalonamento e syscalls definido.
- [x] Contratos de HAL, ZDF, VFS, ZenithFS, ZIPC e ZSF definidos.
- [x] Fronteiras de privilégio, W^X e validação de syscalls definidas.
- [x] Política de erros, panic e logging definida.
- [x] Decisões e limitações registradas.
- [x] Documentos antigos conflitantes com C++/Assembly atualizados ou identificados como históricos.
- [x] README, estado do projeto e configurações apontam para a próxima fase.

## O que permanece para fases posteriores

A Fase 2 fixará versões de ferramentas, flags e build reproduzível. A Fase 3 implementará e testará os tipos e a ABI de baixo nível. A Fase 4 implementará o ZBL conforme o protocolo aqui definido. As fases de kernel implementarão memória, interrupções, escalonamento, drivers e serviços.

Não pertencem à Fase 1: código executável de boot/kernel, um sistema de arquivos operacional, drivers funcionais, syscall handler funcional ou validação de hardware real.

## Resultado

A arquitetura de alto nível e os contratos críticos estão documentados. A implementação poderá começar somente depois que a toolchain reproduzível da Fase 2 estiver pronta.
