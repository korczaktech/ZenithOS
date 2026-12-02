# Fase 10 — Núcleo de execução

**Estado:** concluída e validada pela CI no workflow #257 (build, 8 testes CTest, QEMU/OVMF e GDB).
**Plataforma:** x86_64, kernel higher-half, C++20 freestanding.
**Dependências:** fases 6 (IRQ0/IDT), 7 (PMM), 8 (VMM) e 9 (heap).

## Objetivo

Introduzir execução concorrente por kernel threads, escalonamento round-robin preemptivo, troca de contexto através do frame de interrupção x86_64 e sincronização básica segura contra interrupções locais.

## Implementação

- Estrutura de contexto x86_64 compartilhada entre stubs Assembly, dispatcher e scheduler, incluindo os 22 qwords do frame long-mode (GPRs, vetor/código de erro, RIP/CS/RFLAGS e RSP/SS).
- O epílogo comum restaura o frame retornado pelo dispatcher. IRQ0 e yield por int 0x30 podem restaurar o contexto de outra thread.
- Scheduler round-robin com estados Unused, Ready, Running e Terminated.
- IDs monotônicos e contadores de threads criadas, concluídas e trocas de contexto.
- Criação de kernel threads com entrada void (*)(void*), argumento e stack privada.
- Bootstrap de thread e encerramento automático quando a função de entrada retorna.
- Yield voluntário por int 0x30 e preempção pelo PIT IRQ0 (100 Hz).
- Contexto inicial compatível com o frame de interrupção long-mode completo; RSP inicial e SS atual são definidos explicitamente.
- Stacks estáticas de 16 KiB por slot, até 16 slots incluindo a thread de boot.
- Spinlock com aquisição atômica, pause, salvamento de RFLAGS e desabilitação/restauração de interrupções locais. LockGuard fornece liberação por escopo.
- Teste no boot executa duas threads que alternam voluntariamente, terminam e retornam à thread de boot.

## API

- initialize(): registra a thread de boot como contexto inicial.
- create_thread(entry, argument): cria thread pronta e retorna ID, ou zero em caso de falha.
- start(): inicia escalonamento e retorna quando todas as threads criadas terminarem.
- yield(): cede voluntariamente a CPU.
- exit_current(): encerra a thread atual sem retornar.
- on_interrupt(frame): seleciona o próximo contexto e devolve o frame para o stub Assembly.
- current_thread(), created_threads() e completed_threads(): diagnóstico básico.
- Spinlock::lock/try_lock/unlock e LockGuard: seção crítica IRQ-safe para o modelo single-core.

## Testes

Teste host-side: kernel/tests/scheduler/scheduler_test.cpp.

Cobertura:
- Inicialização, IDs únicos, rejeição de entrada nula e contagem de threads.
- Seleção round-robin entre thread de boot e duas threads prontas.
- Retomada de frame salvo e contador de trocas.
- Aquisição, tentativa recursiva, liberação e RAII do spinlock.

Autoteste QEMU/OVMF:
- Duas threads incrementam contadores independentes e executam yield repetidamente.
- Ambas retornam; o scheduler contabiliza duas conclusões e restaura a thread de boot.
- Smoke test exige ZENITH_SCHEDULER_READY e ZENITH_SCHEDULER_SELF_TEST_PASS.

## Limites explícitos

- A Fase 10 entregou kernel threads em Ring 0. A Fase 16 estende o scheduler com contextos Ring 3, CR3 por processo e atualização de RSP0.
- Single-core: sem balanceamento entre CPUs nem inicialização SMP.
- Até 16 slots fixos, stacks estáticas de 16 KiB; slots terminados não são reutilizados.
- Round-robin sem prioridades, afinidade, sleep, wait queues, semáforos ou mutexes bloqueantes.
- Spinlock IRQ-safe para núcleo único; não declarar suporte SMP.
- Sem salvamento FPU/SSE/AVX; kernel compilado sem MMX/SSE/SSE2.
- Threads compartilham o espaço de endereçamento do kernel. Processos e isolamento pertencem às fases 14–16.
- A thread de boot atua como contexto idle/retorno durante o autoteste.
- Falhas fatais continuam encerrando o kernel.

## Critérios de aceitação

- [x] Frame de interrupção compartilhado entre C++ e Assembly.
- [x] Epílogo restaura frame selecionado pelo dispatcher.
- [x] Thread de boot registrada como contexto inicial.
- [x] Kernel threads com stacks independentes.
- [x] Scheduler round-robin e yield voluntário.
- [x] Preempção pelo timer IRQ0.
- [x] Encerramento de thread e retorno à thread de boot.
- [x] Spinlock IRQ-safe e LockGuard.
- [x] Teste host-side do scheduler e sincronização.
- [x] Autoteste de duas threads no boot QEMU/OVMF.
- [x] Build, 8 testes CTest, boot QEMU/OVMF e GDB aprovados na CI (workflow #257).

## Resultado da validação

- Workflow: [ZenithOS Build #257](https://github.com/korczaktech/ZenithOS/actions/runs/46968802841).
- Build freestanding e validação dos formatos ELF/PE aprovados.
- CTest: 8/8 testes aprovados, incluindo scheduler e spinlock.
- QEMU/OVMF: ZBL, handoff, inicialização do kernel, duas threads, yields, encerramento e retorno à thread de boot aprovados pelo smoke test.
- GDB remoto: conexão e resolução dos símbolos do kernel aprovadas.
