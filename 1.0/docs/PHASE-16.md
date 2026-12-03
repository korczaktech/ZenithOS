# Fase 16 — Ambiente de usuário

**Estado:** concluída e validada pela CI #364 (build, 16 testes CTest, QEMU/OVMF e GDB).  
**Plataforma:** x86_64, long mode, paginação de quatro níveis, C++20 freestanding.  
**Dependências:** fases 6–15.

## Objetivo

Executar programas sem privilégios de kernel, com espaços de endereço isolados, identidade de segurança por processo, carregamento ELF64 e uma fronteira de syscalls que faça a transição segura entre Ring 3 e Ring 0.

## Implementação

### Privilégios e stacks
- GDT própria do kernel com seletores Kernel Code/Data, User Code/Data e TSS.
- TSS x86_64 carregada com LTR; RSP0 atualizado para a stack privilegiada da thread selecionada.
- Cada slot do scheduler possui uma stack de kernel privada de 16 KiB.
- IDT mantém gates de exceção e IRQ; o vetor 0x80 passa a DPL 3 depois da instalação da TSS.
- O epílogo de interrupção restaura DS/ES de acordo com o CPL do frame retornado.
- IRETQ inicia o contexto de usuário com CS 0x1B, SS 0x23, RIP e RSP preparados pelo carregador.

### Processos e memória
- Tabela estática de até 8 processos.
- Estados: Unused, Ready, Running, Exited, Faulted e Reaped.
- Cada processo recebe um espaço de endereço independente criado pelo VMM, com kernel higher-half compartilhado e supervisor-only.
- Páginas de código/dados de usuário usam U/S, NX e W^X.
- Cada processo recebe quatro páginas de stack de usuário; a página abaixo da stack permanece não mapeada como guard page.
- Scheduler alterna CR3 e atualiza TSS.RSP0 ao selecionar outra thread.
- Um processo possui uma thread de execução nesta versão.

### Carregador ELF64
- Parser separado para ELF64 little-endian, ET_EXEC, EM_X86_64.
- Validação de cabeçalho, tabela de program headers, overflow, limites de arquivo, endereços canônicos, faixa de usuário, alinhamento, sobreposição e ponto de entrada.
- Até 16 segmentos PT_LOAD por imagem.
- Segmentos W+X são rejeitados.
- PT_DYNAMIC e PT_INTERP são rejeitados; não há linker dinâmico.
- Memória BSS é zerada; páginas físicas são mapeadas no espaço do processo.
- Falhas durante carregamento fazem rollback das páginas já alocadas.

### Identidade e syscalls
- Cada processo recebe um principal User sem capabilities; o principal é removido no reap.
- A ABI int 0x80 evolui de v1.0 para v1.1: mantém os IDs 0–3 e adiciona Exit (4) e GetProcessId (5). A versão reportada passa a 0x00010001.
- Chamadas CPL3 só são aceitas quando a thread está associada a um processo válido.
- A biblioteca mínima include/zenith/user/syscall.hpp fornece wrappers para thread ID, uptime, yield, versão da ABI, process ID e exit.
- Nenhuma syscall desta fase aceita ponteiros de usuário.

### Falhas e ciclo de vida
- Exceções originadas em Ring 3 (exceto breakpoint) encerram somente o processo ofensivo.
- O kernel registra vetor e endereço de page fault quando aplicável.
- Processos terminados ou faulted podem ser reaproveitados: páginas de usuário, page tables e principal são liberados após retorno ao espaço do kernel.
- A falha de um processo não deve derrubar o kernel nem outros contextos.

## Testes

- Teste host-side do parser ELF64: imagem válida, magic inválido, segmento W+X, endereço de kernel e entry point inválido.
- Compilação freestanding da biblioteca de syscalls de usuário.
- Smoke test QEMU/OVMF carrega um ELF64 de usuário, entra em Ring 3, chama GetAbiVersion, GetProcessId e Yield, e termina via syscall Exit.
- Segundo processo executa UD2; o kernel deve marcá-lo Faulted, registrar vetor 6, reaver seus recursos e continuar executando.
- Build freestanding, CTest, QEMU/OVMF e GDB são critérios obrigatórios de aceitação.

## Limites conhecidos

- Single-core; sem SMP, TLB shootdown remoto ou PCID.
- Até 8 processos e 16 slots totais do scheduler; tabelas e stacks são estáticas.
- Uma thread por processo; sem fork, threads de usuário, espera/joins ou sinais.
- O acesso físico direto usado pelo carregador está limitado aos frames abaixo de 4 GiB, conforme o resolver físico atual.
- O carregador recebe uma imagem ELF já presente em memória do kernel; ainda não há busca/abertura de executáveis pelo VFS.
- ELF é ET_EXEC estático; sem PIE, relocations, PT_DYNAMIC, PT_INTERP, bibliotecas compartilhadas ou linker dinâmico.
- A biblioteca de usuário é somente uma camada de wrappers de syscalls; ainda não existe libc, startup CRT, heap de usuário, argumentos argv/envp ou construtores de executáveis.
- Syscalls não recebem ponteiros; sem copy_from_user/copy_to_user, VFS, descritores por processo ou I/O de usuário.
- Sem demand paging, swap, COW, mmap, memória compartilhada ou recuperação de page faults.
- TSS/RSP0 está implementada; IST dedicada para double fault, NMI e machine check continua pendente.
- O estado FPU/SIMD por thread ainda não é salvo; userland deve evitar FPU/SIMD nesta versão.

## Critérios de aceitação

1. GDT/TSS carregadas e RSP0 válido antes de permitir Ring 3.
2. Transição Ring 0 → Ring 3 e retorno por interrupção/syscall sem corrupção do contexto.
3. ELF inválido é rejeitado antes de executar qualquer instrução.
4. Páginas de usuário não permitem acesso a páginas supervisor-only nem combinação W+X.
5. Syscalls CPL3 exigem processo válido e retornam pela ABI documentada.
6. Falha de usuário encerra apenas o processo e libera seus recursos.
7. Testes ELF, build, CTest, QEMU/OVMF e GDB aprovados.

## Resultado da validação

- Workflow: [ZenithOS Build #364](https://github.com/korczaktech/ZenithOS/actions/runs/46999374693).
- Commit de implementação: 58a3ecbe2ae2dbc67d700ee57d9a3b66c096cbd3.
- Commit de correção de build/teste: d1217baf4f0050127b8f6843af6bce1fe132733e.
- Build freestanding e validação de formatos ELF/PE aprovados.
- CTest: 16/16 testes aprovados, incluindo validação ELF64.
- QEMU/OVMF: carregamento ELF, entrada Ring 3, syscalls GetAbiVersion/GetProcessId/Yield/Exit e isolamento de UD2 aprovados.
- GDB remoto: conexão e resolução de símbolos aprovadas.
