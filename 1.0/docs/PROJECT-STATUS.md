# Estado do projeto ZenithOS

## Estado atual

- Fases concluídas: **0 — Fundação** e **1 — Arquitetura geral** (documentalmente).
- Próxima fase: **2 — Ambiente de desenvolvimento**.
- Versão registrada: 0.0.1.
- Plataforma inicial: x86_64 / UEFI.
- Linguagens: C++20 e Assembly x86_64.
- Kernel: monolítico modular.
- Código funcional de boot/kernel: ainda não declarado.

## Estado por área

| Área | Estado | Evidência / próximo passo |
|---|---|---|
| Fundação do projeto | Concluído | docs/PHASE-0.md |
| Arquitetura geral | Concluído documentalmente | docs/PHASE-1.md e docs/architecture/ |
| Protocolo de boot | Especificado | ZBP v1; implementar após toolchain |
| ABI e convenções | Especificadas | CPU-ABI.md |
| Mapa de memória | Especificado | MEMORY-ARCHITECTURE.md |
| Interrupções | Especificadas | INTERRUPTS.md |
| Contratos de subsistemas | Especificados | SUBSYSTEM-CONTRACTS.md |
| Segurança e erros | Especificados | SECURITY-AND-ERRORS.md |
| Toolchain reproduzível | Planejado | Fase 2 |
| ZBL | Planejado | Sem implementação funcional validada |
| ZK | Planejado | Sem implementação funcional validada |
| HAL / ZDF | Planejado | Sem implementação funcional validada |
| PMM / VMM | Planejado | Sem implementação funcional validada |
| Drivers | Planejado | Sem implementação funcional validada |
| VFS / ZenithFS | Planejado | Sem implementação funcional validada |
| ZIPC / ZSF | Planejado | Sem implementação funcional validada |
| User space / Zeus | Planejado | Sem implementação funcional validada |

## Classificação

- **Planejado:** requisito documentado, sem implementação funcional.
- **Em desenvolvimento:** código sendo produzido, sem aceitação completa.
- **Experimental:** executável, mas com testes ou compatibilidade limitados.
- **Implementado:** integrado e com testes definidos aprovados.
- **Bloqueado:** depende de decisão, recurso ou correção.

## Critérios permanentes

1. Build reproduzível.
2. Testes automatizados por subsistema.
3. Testes de integração em QEMU.
4. Validação em hardware antes de declarar suporte.
5. Revisão de segurança em código privilegiado.
6. Registro de falhas conhecidas.
7. Documentação sincronizada com comportamento real.
8. Nenhuma alegação de suporte sem evidência.

Atualizar este arquivo ao concluir cada fase e sempre que o estado real dos componentes mudar.
