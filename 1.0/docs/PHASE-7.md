# Fase 7 — Gerenciamento de memória física (PMM)

**Estado:** concluída e validada na CI (build, 15/15 testes CTest, QEMU/OVMF e GDB; workflow #360, run ID 46988611789).
**Plataforma:** x86_64, UEFI, kernel higher-half.
**Linguagens:** C++20.
**Dependências:** ZBP v1, ZenithBootInfo v1 e mapa de memória final obtido antes de ExitBootServices.

## Objetivo

Transformar o mapa UEFI normalizado em um conjunto seguro de frames físicos gerenciáveis pelo kernel. O PMM é responsável por reservar memória ocupada, alocar blocos físicos contíguos, liberar somente blocos previamente alocados e manter estatísticas consistentes.

## Implementação

- Unidade mínima de alocação: frame de 4 KiB.
- Algoritmo: buddy allocator por ordens, com blocos de 2^order frames.
- Ordem máxima: 24, limitada a blocos de até 64 GiB.
- Teto de endereço físico gerenciado nesta versão: 64 GiB. Endereços acima desse limite permanecem indisponíveis até uma versão que amplie os metadados e valide a largura física da CPU.
- Mapa de elegibilidade por bitmap, mapas de blocos livres por ordem e metadado de ordem para detectar liberações inválidas.
- A inicialização admite somente entradas MemoryType::Usable e exige páginas completas alinhadas a 4 KiB.
- Entradas não utilizáveis prevalecem sobre entradas utilizáveis em qualquer sobreposição.
- Os primeiros 1 MiB, endereço físico zero, segmentos físicos do kernel, BootInfo e arrays referenciados são explicitamente excluídos.
- MMIO, framebuffer, ACPI, firmware, bootloader, page tables e memória ruim nunca entram no pool comum.
- A construção inicial divide as regiões livres em blocos alinhados; a alocação divide blocos maiores e a liberação coalesce buddies livres.
- Alocações não zeram os frames. O subsistema consumidor deve inicializar a memória antes de expô-la a código ou dados.
- O PMM não chama UEFI e não depende de serviços de firmware após ExitBootServices.

## API

Arquivo público: include/zenith/mm/physical.hpp.

- initialize(boot_info): valida o contrato do BootInfo e constrói os mapas do buddy allocator.
- allocate(order): aloca 2^order frames contíguos, alinhados ao tamanho do bloco; retorna endereço físico ou zero.
- release(address, order): libera somente o bloco que foi alocado com a mesma ordem.
- allocate_frame() / free_frame(address): conveniência para ordem zero.
- statistics(): informa frames totais representáveis, gerenciáveis, livres, alocados e limite físico.
- is_managed(address): verifica se um frame alinhado pertence à RAM elegível.
- is_allocated(address): confirma que o frame pertence a um bloco atualmente alocado, incluindo frames interiores de blocos multi-frame.

## Reservas e ownership

O PMM usa o tipo normalizado do ZBL como fonte de autoridade. Apenas Usable pode ser admitido. Tipos reclaimable ainda não são liberados nesta fase: BootInfo e estruturas do boot continuam reservados até existir uma rotina explícita de cópia e reclaim. O mesmo vale para ACPI Reclaimable.

O PMM reserva novamente os segmentos físicos do kernel mesmo que o mapa de firmware esteja incorreto. A API não oferece uma função genérica para liberar reservas; isso evita que um consumidor devolva ao pool uma região que nunca possuiu.

## Concorrência e limites

- Esta fase inicializa o PMM antes de habilitar interrupções.
- As operações públicas do PMM são serializadas por spinlock com interrupções locais desabilitadas durante a seção crítica. Isso protege contra reentrada por IRQ/preempção no alvo single-core; SMP e locks por zona continuam fora do escopo.
- Não há alocação com restrições DMA, zonas NUMA, páginas huge, zeroing automático, scrubbing, hotplug ou reclaim dinâmico.
- O PMM conhece endereços físicos, mas não cria mapeamentos virtuais para acessá-los. O acesso a frames fora dos mapeamentos existentes depende da Fase 8 (VMM/direct map).
- O limite de 64 GiB é uma restrição explícita da implementação, não uma afirmação sobre a capacidade máxima do hardware.

## Testes

Teste host-side: kernel/tests/mm/physical_test.cpp, integrado ao CTest.

Cobertura:
- Construção do pool a partir de descritores sintéticos.
- Precedência de regiões reservadas e exclusão explícita de backing pages do kernel.
- Exclusão de endereço zero, low memory e endereços desalinhados.
- Alocação de ordem zero e blocos contíguos de ordens maiores.
- Alinhamento natural dos blocos.
- Liberação com ordem correta, rejeição de ordem incorreta e double free.
- Contabilidade de frames livres e alocados.
- Consulta de ownership: frames livres não são reportados como alocados.
- Rejeição de BootInfo com tamanho de descritor inválido.
- Teste de estresse esgota os 2302 frames elegíveis do mapa sintético, verifica falha limpa por falta de memória e libera todos os frames em ordem inversa, confirmando a recuperação da contabilidade.
- Smoke test em QEMU exige ZENITH_PMM_READY e ZENITH_PMM_SELF_TEST_PASS.

## Critérios de aceitação

- [x] API e implementação PMM integradas ao kernel.
- [x] Frames de 4 KiB e alocação buddy por ordens.
- [x] Reservas de firmware, kernel, BootInfo e low memory.
- [x] Rejeição de liberação inválida e double free.
- [x] Estatísticas de frames gerenciáveis, livres e alocados.
- [x] Serialização das operações públicas contra reentrada por interrupção/preempção em single-core.
- [x] Teste de exaustão completa e recuperação do pool.
- [x] Testes host-side integrados ao CTest.
- [x] Autoteste de alocação/liberação executado durante a inicialização do kernel.
- [x] Build e CTest aprovados na CI.
- [x] Boot QEMU/OVMF aprovado com marcadores do PMM.
