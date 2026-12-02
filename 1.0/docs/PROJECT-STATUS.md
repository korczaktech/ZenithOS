# Estado do projeto ZenithOS

## Estado atual

- Fase atual: **Fase 1 — Arquitetura geral** (Fase 0 concluída documentalmente).
- Versão registrada: 0.0.1.
- Plataforma inicial: x86_64 / UEFI.
- Linguagens: C++20 e Assembly x86_64.
- Kernel: monolítico modular.
- Implementação funcional do sistema: ainda não declarada.

## Estado por subsistema

| Componente | Estado | Observação |
|---|---|---|
| Definição do projeto | Concluído | Documentada na Fase 0 |
| Arquitetura de alto nível | Definida | Contratos detalhados pendentes da Fase 1 |
| Toolchain | Planejada | Ambiente reproduzível pendente da Fase 2 |
| ZBL | Planejado | Sem implementação funcional validada |
| ZK | Planejado | Sem implementação funcional validada |
| HAL x86_64 | Planejado | Interfaces pendentes |
| Gerenciamento de memória | Planejado | Sem implementação funcional validada |
| Interrupções | Planejado | Sem implementação funcional validada |
| ZDF e drivers | Planejado | Sem implementação funcional validada |
| ZenithFS / VFS | Planejado | Especificação detalhada pendente |
| ZIPC | Planejado | Especificação detalhada pendente |
| ZSF | Planejado | Especificação detalhada pendente |
| Zeus | Planejado | Sem implementação funcional validada |
| Ambiente gráfico | Planejado | Fora das primeiras entregas de boot |

## Regras de classificação

- **Planejado:** requisito documentado, sem implementação funcional.
- **Em desenvolvimento:** código está sendo produzido, ainda sem aceitação completa.
- **Experimental:** existe implementação executável, mas testes ou compatibilidade são limitados.
- **Implementado:** integração concluída e testes definidos aprovados.
- **Bloqueado:** depende de decisão, recurso ou correção que impede avanço.

## Critérios permanentes de qualidade

1. Build reproduzível.
2. Testes automatizados por subsistema.
3. Testes de integração no ambiente de referência.
4. Verificação em hardware real antes de declarar suporte ao dispositivo.
5. Revisão de segurança para código privilegiado.
6. Registro de falhas conhecidas.
7. Documentação sincronizada com o comportamento real.
8. Nenhuma alegação de suporte sem evidência verificável.

Este arquivo deve ser atualizado ao fim de cada fase e sempre que o estado real dos componentes mudar.
