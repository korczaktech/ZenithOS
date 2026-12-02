# Estado do projeto ZenithOS

## Estado atual

- Fases 0 e 1: concluídas documentalmente.
- Fase 2 — Ambiente de desenvolvimento: implementada e validada pela CI.
- Fase 3 — Base de baixo nível: implementada e validada pela CI.
- Fase 4 — ZBL: implementada e validada com boot real do kernel em QEMU/OVMF.
- Próxima fase: 5 — bootstrap e inicialização do kernel.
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
| Kernel ELF64 higher-half | Inicializado via ZBL em QEMU/OVMF | kernel/core/kernel.cpp e scripts/uefi-smoke.sh |
| ZBL UEFI / ELF64 loader | Implementado e testado | boot/zbl e docs/PHASE-4.md |
| ZenithBootInfo v1 | Entregue em RDI e validado no entry do kernel; consumo completo fica para a Fase 5 | include/zenith/abi/boot_info.hpp e kernel/core/kernel.cpp |
| QEMU/OVMF | Boot completo aprovado | scripts/uefi-smoke.sh |
| GDB remoto | Smoke test de conexão e símbolos aprovado | scripts/gdb-smoke.sh |
| Workflow de CI | Verde | .github/workflows/build.yml |
| IDT, PMM e VMM próprios | Planejados | Fase 5 e posteriores |
| HAL / ZDF e drivers | Planejados | fases posteriores |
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
4. Testes em hardware antes de declarar suporte.
5. Revisão de segurança em código privilegiado.
6. Registro de falhas conhecidas.
7. Documentação sincronizada com comportamento real.
8. Nenhuma alegação de suporte sem evidência.
