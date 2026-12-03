# Roadmap de desenvolvimento do ZenithOS

O roadmap define a sequência de construção. Uma fase só é concluída quando seus entregáveis estão documentados, integrados e validados.

| Fase | Nome | Resultado esperado |
|---:|---|---|
| 0 | Fundação e definição | Identidade, escopo, decisões técnicas, organização e critérios definidos |
| 1 | Arquitetura geral | Contratos entre boot, kernel, plataforma e subsistemas especificados |
| 2 | Ambiente de desenvolvimento | Toolchain cruzada, build reproduzível, QEMU e GDB funcionais |
| 3 | Base de baixo nível | ABI interna, tipos fundamentais e integração C++/Assembly |
| 4 | ZBL — Bootloader | Aplicação UEFI carrega kernel ELF64 e executa handoff validado |
| 5 | Inicialização do kernel | Entry point, pilha, estado inicial e runtime mínimo do kernel |
| 6 | Interrupções e exceções | IDT, exceções de CPU, IRQs e temporizador |
| 7 | Memória física | Mapa de memória e alocador de páginas físicas |
| 8 | Memória virtual | Paginação x86_64, page tables e proteção |
| 9 | Memória do kernel | Heap, alocadores e diagnóstico de memória |
| 10 | Núcleo de execução | Threads, scheduler, troca de contexto e sincronização |
| 11 | Drivers e hardware | ZDF, barramentos e drivers essenciais |
| 12 | Sistema de arquivos | VFS, ZenithFS, leitura, escrita e recuperação |
| 13 | Entrada e saída | Interfaces uniformes de I/O para kernel e aplicações |
| 14 | Segurança | Privilégios, isolamento e controle de acesso |
| 15 | Syscalls | ABI de chamadas de sistema validada |
| 16 | Ambiente de usuário | Carregador ELF64 estático, wrappers de syscalls, processos isolados e execução em Ring 3 |
| 17 | Interface do sistema | Zeus, shell e interface básica de usuário |
| 18 | Recursos avançados | Rede, USB, áudio, energia e suporte ampliado |
| 19 | Integração completa | Subsistemas integrados e testes de ponta a ponta |
| 20 | Testes e estabilidade | Testes de estresse, segurança, compatibilidade e otimização |
| 21 | Finalização | Documentação, instalação, recuperação e versão estável |

## Estado de execução

- Fases 0 a 5: concluídas conforme seus critérios documentados.
- Fase 6: IDT de 256 vetores, stubs completos, PIC/PIT, filtragem de IRQs espúrias e tratamento fatal de vetores desconhecidos implementados e validados.
- Fase 7: PMM buddy com exclusão local single-core, teste de exaustão e recuperação do pool implementados e validados.
- Fase 8: VMM de quatro níveis com ownership de raízes, rollback de mapeamento e exclusão local single-core implementado e validado.
- Fase 9: heap de kernel implementado e validado em build, CTest, QEMU/OVMF e GDB.
- Fase 10: concluída e validada em build, 8 testes CTest, QEMU/OVMF e GDB (workflow #257).
- Fase 11: ZDF, enumeração PCI e UART 16550 concluídos e validados em build, 10 testes CTest, QEMU/OVMF e GDB (workflow #276).
- Fase 12: VFS, interface de bloco e ZenithFS v1 concluídos e validados em build, 12 testes CTest, QEMU/OVMF e GDB (workflow #304).
- Fase 13: I/O genérico, handles, permissões, read/write/poll/control e UART serial0 concluídos e validados em build, 13 testes CTest, QEMU/OVMF e GDB (workflow #323).
- Fase 14: principals, ACLs, capabilities e autorização de dispositivos I/O concluídos e validados em build, 14 testes CTest, QEMU/OVMF e GDB (workflow #347).
- Fase 15: ABI de syscalls v1.0 via int 0x80 e integração com scheduler/temporizador implementadas e validadas em build, 15 testes CTest, QEMU/OVMF e GDB (workflow #352, run ID 46984954998).
- Fase 16: GDT/TSS, RSP0 por thread, processos com principals User, parser/carregador ELF64 estático, espaços de endereço por processo, execução Ring 3, syscalls CPL3 v1.1, biblioteca mínima de syscalls e isolamento/reap de falhas implementados e validados em build, 16 testes CTest, QEMU/OVMF e GDB (workflow #364, run ID 46999374693).
- Fase 17: Zeus serial COM1 integrado ao boot; prompt, edição de linha, dez comandos nativos e ciclo logout/nova sessão implementados e validados em build, CTest, QEMU/OVMF e GDB (workflow #382).\n- Fase 18: em desenvolvimento. Parsers Ethernet/IPv4/UDP, buffer PCM, validação de descritores USB, parsing ACPI RSDP/SDT/MADT e topologia SMP implementados; build, CTest, QEMU/OVMF e GDB aprovados (workflow #383). Drivers e integração física ainda pendentes; ver docs/PHASE-18.md.

## Regras de avanço

- Cada fase declara escopo, pré-requisitos, entregáveis e critérios de aceitação.
- Não iniciar uma fase dependente de contratos indefinidos.
- Testes acompanham a implementação.
- Falhas conhecidas são registradas e classificadas.
- Recursos não testados não podem ser anunciados como suportados.
- Mudanças arquiteturais atualizam os documentos afetados.

## Critério de conclusão

O ZenithOS será considerado pronto para uma versão estável quando inicializar em plataformas declaradas suportadas, executar seus subsistemas essenciais, proteger memória e processos, operar armazenamento com integridade, oferecer interfaces funcionais e passar por testes em QEMU e hardware real.

Não é tecnicamente possível provar ausência absoluta de erros em todo cenário. O objetivo verificável é não possuir defeitos conhecidos bloqueadores nos cenários de suporte declarados.
