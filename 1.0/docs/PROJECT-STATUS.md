# Estado do projeto ZenithOS

## Estado atual

- Fases 0 e 1: concluídas documentalmente.
- Fase 2 — Ambiente de desenvolvimento: estrutura e scripts implementados; validar pela execução mais recente da CI.
- Fase 3 — Base de baixo nível: implementação adicionada; testes ABI aguardam CI.
- Próxima fase após validação: 3 — Base de baixo nível e ABI.
- Versão: 0.0.1.
- Plataforma: x86_64 / UEFI.
- Linguagens: C++20 e Assembly x86_64.
- Kernel: monolítico modular.

## Estado por área

| Área | Estado | Evidência / próximo passo |
|---|---|---|
| Fundação | Concluída | docs/PHASE-0.md |
| Arquitetura | Concluída documentalmente | docs/PHASE-1.md |
| ABI x86_64 e tipos fundamentais | Implementação adicionada; aguardando CI | include/zenith e kernel/tests/abi |
| Toolchain C++20/NASM/LLVM | Implementada, não executada aqui | CMakeLists.txt |
| Kernel ELF64 mínimo | Experimental, build pendente | kernel/core/kernel.cpp e entry.asm |
| Aplicação UEFI PE32+ de teste | Experimental, build pendente | boot/zbl/source/uefi_smoke.cpp |
| Validação ELF/PE | Implementada | scripts/validate-artifacts.py |
| QEMU/OVMF | Script implementado, pendente de execução | scripts/uefi-smoke.sh |
| GDB remoto | Script implementado, pendente de execução | scripts/gdb-smoke.sh |
| Workflow de CI | Ativo; primeira execução pendente de confirmação | .github/workflows/build.yml |
| ZBL ELF loader / ZBP | Planejado | Fase 4 |
| Inicialização real do kernel | Planejada | Fase 5 |
| HAL / ZDF, PMM / VMM, drivers | Planejados | fases posteriores |
| VFS / ZenithFS, ZIPC / ZSF | Planejados | fases posteriores |
| User space / Zeus | Planejados | fases posteriores |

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
