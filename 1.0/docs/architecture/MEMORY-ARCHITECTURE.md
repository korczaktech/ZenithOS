# Arquitetura de memória do ZenithOS

**Plataforma:** x86_64  
**Modelo inicial:** paginação de quatro níveis, páginas base de 4 KiB  
**Responsáveis:** ZBL no handoff; ZK depois da transferência

## 1. Requisitos de CPU

A plataforma suportada inicialmente deve oferecer long mode, CPUID, SSE2, NX e Local APIC. O ZBL verifica os recursos obrigatórios antes de carregar o kernel. Recursos opcionais, como páginas de 1 GiB, PCID, INVPCID, SMEP, SMAP, XSAVE e TSC deadline, são anunciados por bits e nunca presumidos.

A primeira versão não usa LA57. Endereços virtuais precisam ser canônicos segundo o modo de 48 bits.

## 2. Páginas e endereços

- Página física/virtual base: 4 KiB.
- Níveis: PML4, PDPT, PD e PT.
- Páginas grandes de 2 MiB podem ser usadas após validação de alinhamento e atributos.
- Páginas de 1 GiB são opcionais e dependem de CPUID.
- Endereços físicos suportados são limitados pela largura física reportada pela CPU e pelos recursos de plataforma.
- Endereço físico, endereço virtual e ponteiro C++ são tipos conceitualmente diferentes; conversões precisam de funções explícitas.
- Endereços de MMIO nunca são tratados como RAM comum.

## 3. Layout virtual de referência

O layout abaixo é reservado como contrato inicial para 48-bit canonical addressing. O uso efetivo de cada intervalo deve respeitar limites e guard pages.

| Região | Intervalo virtual | Uso |
|---|---|---|
| Null guard | `0x0000000000000000–0x000000000000FFFF` | sempre não mapeado |
| Bootstrap identity map | `0x0000000000000000–0x0000007FFFFFFFFF` | janela supervisor-only herdada do ZBL; reservada nesta fase |
| User space inicial | `0x0000008000000000–0x00007FFFFFFFFFFF` | PML4[1..255], espaços independentes por processo |
| Non-canonical gap | `0x0000800000000000–0xFFFF7FFFFFFFFFFF` | não utilizável em 4-level paging |
| Kernel lower reservations | `0xFFFF800000000000–0xFFFF8FFFFFFFFFFF` | espaço reservado para expansão |
| Direct physical map | `0xFFFF900000000000–0xFFFFCFFFFFFFFFFF` | janela de até 64 TiB para RAM física |
| Kernel vmalloc | `0xFFFFD00000000000–0xFFFFDFFFFFFFFFFF` | mapeamentos virtuais dinâmicos e heap |
| Kernel modules / reserved | `0xFFFFE00000000000–0xFFFFFEFFFFFFFFFF` | expansão, módulos e regiões reservadas |
| Kernel image | `0xFFFFFFFF80000000–0xFFFFFFFFFFFFFFFF` | imagem ELF do kernel e áreas próximas |

O direct map só cobre memória física realmente existente e permitida. O endereço virtual correspondente é calculado por uma função centralizada, após verificar que o endereço físico cabe na janela e na largura física da CPU. Não se cria mapeamento direto de MMIO como se fosse RAM.

O kernel image é ligado para a região superior indicada. O linker script define seções e permissões. O tamanho máximo disponível deve ser verificado no link; não pode haver sobreposição com outras regiões reservadas.

## 4. Permissões

- User bit é definido somente em páginas de processo que podem ser acessadas em Ring 3.
- Páginas do kernel nunca são user-accessible.
- Código é read-only e executable; dados são writable e non-executable.
- W^X é regra: nenhuma página pode ser writable e executable simultaneamente.
- NX é habilitado globalmente.
- CR0.WP é habilitado para que escritas supervisor respeitem páginas read-only.
- SMEP e SMAP são habilitados quando suportados e depois de preparar código compatível.
- Guard pages cercam stacks e regiões críticas sempre que viável.
- Páginas MMIO usam atributos de cache apropriados (UC ou WC conforme dispositivo); nunca WB por padrão sem justificativa.

## 5. Mapa físico normalizado

O ZBL converte o mapa UEFI em entradas ZenithMemoryMap. Tipos: Usable, Reserved, BootReclaimable, AcpiReclaimable, AcpiNvs, Mmio, Framebuffer, Kernel, Bootloader, PageTables e BadMemory.

Regras:
1. Endereços e tamanhos são validados contra overflow.
2. Entradas são alinhadas/normalizadas para páginas sem tornar regiões reservadas utilizáveis.
3. Entradas são ordenadas e não se sobrepõem.
4. Lacunas permanecem indisponíveis.
5. Tipos desconhecidos são Reserved.
6. Reservas do kernel, page tables, stacks, BootInfo e artefatos carregados prevalecem sobre a classificação genérica de firmware.
7. ACPI NVS, MMIO, framebuffer e BadMemory nunca são entregues ao alocador de RAM.

## 6. Gerenciador físico (PMM)

A unidade de alocação é um frame de 4 KiB. A implementação inicial usa buddy allocator por ordens, com mapas de blocos livres e metadados estáticos reservados na imagem do kernel. Operações públicas são protegidas por spinlock com interrupções locais desabilitadas, adequado ao kernel single-core atual. O limite físico inicial é 64 GiB e poderá ser ampliado quando o formato dos metadados e a largura física da CPU forem tratados de forma dinâmica.

Contrato conceitual:
- allocate(order, constraints) retorna endereço físico alinhado ou erro.
- free(address, order) exige bloco válido, alinhado, alocado e de propriedade do chamador.
- reserve(range, reason) retira uma região do pool.
- release(range, type) só libera tipos expressamente reclaimáveis.
- estatísticas distinguem total, livre, reservado e alocado.

O PMM nunca devolve frames de kernel, page tables ativos, ACPI NVS, MMIO, framebuffer ou memória marcada como ruim.

## 7. Gerenciador virtual (VMM)

A implementação inicial está em include/zenith/mm/virtual.hpp e kernel/mm/virtual.cpp. Ela cria PML4s independentes, herda PML4[0] (identity map supervisor do bootstrap) e PML4[511] (imagem higher-half do kernel), reserva PML4[510] para o slot recursivo e usa PML4[1..255] para mapeamentos privados de usuário.

A API suporta mapeamento, desmapeamento, proteção e tradução de páginas de 4 KiB na faixa privada PML4[1..255], troca de CR3, invalidação TLB local via INVLPG e diagnóstico de page faults. Operações VMM são serializadas por spinlock local com interrupções desabilitadas; raízes privadas devem pertencer ao rastreador do VMM e falhas na criação de níveis intermediários fazem rollback. A imagem compartilhada do kernel em PML4[511] não pode ser alterada pela API de espaços de usuário. Mapeamentos de usuário exigem frames já alocados pelo PMM e rejeitam frames livres e page tables rastreadas pelo VMM; o rastreador inicial comporta até 4096 frames de page tables. RW/US são permissões cumulativas ao longo da árvore; NX é herdado se qualquer nível o definir. W^X é imposto pela API. A tradução reconhece também páginas grandes de 2 MiB e 1 GiB herdadas do bootloader.

Limites desta versão: o identity map supervisor continua ativo; tabelas de página alocadas pelo PMM precisam estar abaixo de 4 GiB; a API não cria huge pages nem mapeia MMIO; não existe TLB shootdown SMP, PCID, demand paging ou recuperação de page faults. A faixa de usuário começa em 512 GiB para não colidir com PML4[0]. Cada processo terá um espaço independente, com a imagem do kernel compartilhada e supervisor-only.

## 8. Boot e reclaim

O ZBL fornece page tables finais, identity map de 0–4 GiB por páginas grandes e mapeamentos higher-half do kernel. O VMM preserva a entrada PML4[0] supervisor-only para manter a stack de bootstrap e os ponteiros de BootInfo acessíveis durante a transição, mas divide o primeiro bloco de 2 MiB em páginas de 4 KiB e deixa os primeiros 64 KiB não mapeados como null guard. A remoção desse identity map exige primeiro migrar stack e dados de boot para endereços virtuais permanentes; isso permanece fora do escopo da Fase 8. O direct map ainda não é criado.

## 9. Heap do kernel\n\nA Fase 9 fornece uma arena estática de 2 MiB, alinhada a 4 KiB e armazenada na BSS do kernel. O allocator usa cabeçalhos com boundary tags e lista de blocos livres, divide blocos sob demanda e coalesce vizinhos na liberação. A API explícita em include/zenith/mm/heap.hpp oferece allocate, allocate_zeroed, deallocate, reallocate, owns, validate e statistics. O alinhamento permitido vai de 16 a 4096 bytes; canários de fim de bloco e magic dos cabeçalhos permitem detectar algumas classes de corrupção.\n\nA arena não cresce nem devolve páginas ao PMM nesta versão. O heap é single-core, sem locks e sem integração automática com malloc/free ou new/delete. A capacidade é fixa em 2 MiB; o limite e os padrões de falha estão descritos em docs/PHASE-9.md.\n\n## 10. Concorrência e TLB

Alocadores e estruturas de página devem definir suas regras de lock. A invalidação TLB em SMP usa IPI de shootdown e confirmação dos CPUs participantes. Não se libera uma página enquanto outro CPU puder manter tradução válida para ela.

## 11. Critérios de validação futura

- Mapa de memória sem overflow, sobreposição ou regiões indevidamente livres.
- Alocação/liberação sem vazamento ou double free.
- Proteção de páginas e W^X verificadas.
- Isolamento de espaço de endereço entre processos.
- TLB shootdown testado em SMP.
- Testes de limites, fragmentação, pressão e falhas de alocação.
