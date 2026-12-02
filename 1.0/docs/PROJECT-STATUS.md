# Estado do projeto ZenithOS

## Estado atual

- Fases 0 e 1: concluídas documentalmente.
- Fase 2 — Ambiente de desenvolvimento: implementada e validada pela CI.
- Fase 3 — Base de baixo nível: implementada e validada pela CI.
- Fase 4 — ZBL: implementação integrada; validação de boot em QEMU/OVMF em andamento.
- Próxima fase: 5 — inicialização e bootstrap do kernel (após aceitação completa da Fase 4).
- Versão: 0.0.1.
- Plataforma: x86_64 / UEFI.
- Linguagens: C++20 e Assembly x86_64.
- Kernel: monolítico modular.

## Estado por área

| Área | Estado | Evidência / próximo passo |
|---|---|---|
| Fundação | Concluída | docs/PHASE-0.md |
| Arquitetura | Concluída documentalmente | docs/PHASE-1.md |
| ABI x86_64 e tipos fundamentais | Implementada e testada | include/zenith e kernel/tests/abi |
| Toolchain C++20/NASM/LLVM | Build validado em CI | CMakeLists.txt |
| Kernel ELF64 mínimo | Compilado; ainda não inicializado via ZBL | kernel/core/kernel.cpp e entry.asm |
| Aplicação UEFI PE32+ de teste | Executada em OVMF/QEMU | boot/zbl/source/uefi_smoke.cpp |
| Validação ELF/PE | Implementada | scripts/validate-artifacts.py |
| QEMU/OVMF | Smoke test aprovado | scripts/uefi-smoke.sh |
| GDB remoto | Smoke test aprovado | scripts/gdb-smoke.sh |
| Workflow de CI | Verde | .github/workflows/build.yml |
| ZBL ELF loader / ZBP | Em desenvolvimento | boot/zbl/source/main.cpp e PHASE-4.md |
| Inicialização real do kernel | Em validação de integração | scripts/uefi-smoke.sh |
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
