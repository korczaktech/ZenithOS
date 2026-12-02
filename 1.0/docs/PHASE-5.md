# Fase 5 — Inicialização do kernel

**Estado:** implementação integrada; validação final pela CI em andamento.
**Plataforma:** x86_64 UEFI, long mode, higher-half.
**Linguagens:** C++20 e NASM.

## Objetivo

Receber o controle do ZBL, transformar o ambiente de handoff em um ambiente de execução C/C++ determinístico e iniciar o runtime mínimo do kernel, sem antecipar os subsistemas das fases seguintes.

## Implementação

- Entry point _start em NASM como primeira instrução executada pelo kernel.
- Preservação do ponteiro ZenithBootInfo recebido em RDI durante o bootstrap.
- Verificação básica da stack fornecida pelo ZBL e alinhamento de RSP em 16 bytes antes da chamada C++.
- Limpeza explícita de DF e manutenção de IF desabilitado.
- Limpeza da região BSS usando os limites __bss_start e __bss_end exportados pelo linker.
- Verificação de dados inicializados (.data) por meio de um valor sentinela preservado no ELF.
- Configuração determinística de CR0: MP e NE habilitados; EM e TS desabilitados.
- Configuração de CR4.OSFXSR e CR4.OSXMMEXCPT; OSXSAVE permanece desabilitado nesta fase.
- Inicialização x87 com FNINIT e MXCSR no valor padrão 0x1F80.
- Runtime C++ com execução de .preinit_array e .init_array após a validação do BootInfo.
- Primitivas freestanding memset, memcpy, memmove e memcmp.
- Validação do BootInfo, mapa de memória e segmentos ELF antes do uso.
- Caminho de panic mínimo via debug port 0xE9, seguido de halt seguro.
- Retorno inesperado de kernel_main também termina em loop CLI; HLT.

## Sequência de inicialização

1. ZBL entrega RDI, RSP, CR3 e o estado descrito no ZBP v1.
2. _start desabilita interrupções e limpa DF.
3. Preserva RDI, valida que RSP não seja nulo e alinha a stack.
4. Limpa BSS sem perder o ponteiro BootInfo.
5. Inicializa CR0, CR4, x87 e MXCSR.
6. Chama kernel_main com ABI System V AMD64.
7. Kernel valida o BootInfo e o estado de CPU.
8. Kernel confirma BSS zerada e executa os arrays de inicialização C++.
9. Executa a prova ABI e entra no estado idle mínimo (CLI; HLT).

## Testes e evidências

- Teste host-side de memset, memcpy, memmove (sobreposição nos dois sentidos) e memcmp.
- CTest integra os testes de runtime com os testes ABI, ELF e formatos.
- Boot QEMU/OVMF exige ZENITH_BOOTINFO_PASS, ZENITH_CPU_STATE_PASS, ZENITH_BSS_PASS, ZENITH_DATA_PASS, ZENITH_CXX_RUNTIME_PASS, ZENITH_ABI_PASS e ZENITH_KERNEL_ENTRY_READY.
- O teste de CPU verifica CR0, CR4, IF, DF, x87 control word e MXCSR.
- O boot smoke valida o fluxo real ZBL → ExitBootServices → _start → kernel_main.

## Limites conhecidos

- A stack continua sendo a stack fixa de 64 KiB fornecida pelo ZBL; guard pages e stacks por CPU ficam para fases futuras.
- Não há IDT nem handlers próprios nesta fase. Uma exceção de CPU ainda pode terminar em triple fault.
- Não há PMM, VMM, heap, scheduler, SMP, TSS, drivers ou console gráfico.
- O runtime não implementa new/delete, unwinding, exceções, RTTI, atexit ou destrutores globais.
- O estado AVX/XSAVE não é habilitado; código do kernel permanece compilado sem MMX/SSE/SSE2 automático.
- O output de diagnóstico usa apenas o debug port 0xE9, disponível nos testes QEMU.

## Critérios de aceitação

- [x] Entry point Assembly integrado ao ELF do kernel.
- [x] Preservação do BootInfo e alinhamento da stack System V.
- [x] BSS zerada antes da entrada C++.
- [x] Dados inicializados preservados no segmento ELF.
- [x] Estado inicial de CPU e FPU/SSE determinístico.
- [x] Inicializadores globais C++ executados.
- [x] Runtime mínimo de memória freestanding.
- [x] Panic e halt mínimos.
- [x] Testes de runtime integrados ao CTest.
- [x] Boot QEMU/OVMF valida todos os estágios do bootstrap.
- [ ] CI completa aprovada.
