# Zenith Boot Protocol — ZBP v1

**Estado:** contrato arquitetural definido na Fase 1  
**Produtor:** ZBL  
**Consumidor:** Zenith Kernel  
**Firmware:** UEFI x86_64

## 1. Sequência de boot

1. O firmware UEFI carrega `BOOTX64.EFI` a partir da mídia de boot.
2. O ZBL valida a plataforma e consulta recursos por meio de UEFI Boot Services.
3. O ZBL localiza e valida `zenith.elf`.
4. O ZBL valida os cabeçalhos ELF64 e cada segmento PT_LOAD.
5. O ZBL aloca páginas físicas para segmentos, pilha inicial do kernel, BootInfo e tabelas de páginas.
6. O ZBL copia `p_filesz` bytes de cada segmento e zera a região restante até `p_memsz`.
7. O ZBL coleta ACPI RSDP, GOP framebuffer, CPU features e mapa de memória.
8. O ZBL cria tabelas de páginas de quatro níveis e mapeia kernel, BootInfo e as páginas temporárias necessárias ao handoff.
9. O ZBL obtém o mapa UEFI final e chama ExitBootServices com a chave correspondente. Se a chave ficar inválida, atualiza o mapa e tenta novamente sem introduzir alocações desnecessárias.
10. Depois de ExitBootServices bem-sucedido, o ZBL não chama mais Boot Services.
11. O ZBL ativa o CR3 preparado, instala GDT/estado de CPU acordados e salta para o entry point do kernel.
12. O kernel copia os dados que precisa preservar, instala seu ambiente inicial e remove o mapeamento de identidade temporário.

Nenhuma alocação ou chamada de Boot Services é permitida após o ExitBootServices bem-sucedido.

## 2. Artefato do kernel

O kernel deverá ser:

- ELF64, little-endian.
- `e_machine = EM_X86_64`.
- `e_type = ET_EXEC`.
- Estático, sem `PT_INTERP`, sem dependências dinâmicas e sem relocação dinâmica em runtime.
- Com entry point dentro de um segmento `PT_LOAD` executável.
- Com segmentos sem sobreposição virtual inválida.
- Com `p_memsz >= p_filesz`.
- Com alinhamento compatível com páginas de 4 KiB; para p_align maior que 1, p_vaddr e p_offset devem ser congruentes módulo p_align.
- Com permissões de segmento respeitadas.

O endereço virtual de cada segmento vem de `p_vaddr`. O ZBL aloca backing pages físicos onde houver memória disponível e mapeia essas páginas no endereço virtual pedido pelo ELF. `p_paddr` não determina o endereço físico de carga. O linker script deve produzir endereços virtuais de kernel na região definida em MEMORY-ARCHITECTURE.md.

Segmentos simultaneamente graváveis e executáveis são rejeitados. O ZBL deve rejeitar arquivos truncados, cabeçalhos fora dos limites, tamanhos inconsistentes, endereços não canônicos, overflow aritmético, segmentos sobrepostos indevidamente e entry point inválido.

## 3. ZenithBootInfo v1

O ZBL entrega um bloco de informações versionado, independente dos tipos internos da UEFI. A estrutura e todas as entradas usam little-endian, inteiros de largura fixa, alinhamento de 8 bytes e campos reservados zerados. Nenhum ponteiro ou tipo UEFI é exposto como contrato público.

O registrador RDI contém o endereço virtual de `ZenithBootInfo`. O bloco e os arrays apontados permanecem acessíveis por mapeamento de identidade temporário durante o início do kernel. O kernel deve copiar os dados necessários antes de remover esse mapeamento.

### Cabeçalho obrigatório

| Campo | Tipo | Regra |
|---|---|---|
| magic | u64 | `0x5A454E4954484249` |
| version_major | u16 | 1 |
| version_minor | u16 | 0 |
| header_size | u32 | tamanho do cabeçalho v1 |
| total_size | u64 | tamanho total do bloco principal |
| flags | u64 | capacidades e presença de campos opcionais |
| memory_map_address | u64 | ponteiro virtual temporariamente identity-mapped |
| memory_map_count | u64 | quantidade de entradas |
| memory_map_entry_size | u32 | tamanho de cada entrada |
| kernel_segment_count | u32 | quantidade de segmentos carregados |
| kernel_segments_address | u64 | ponteiro virtual temporariamente identity-mapped |
| rsdp_physical_address | u64 | endereço físico ACPI RSDP ou zero |
| framebuffer | estrutura | informações GOP ou estrutura zerada |
| cpu_info | estrutura | fabricante, família/modelo e recursos detectados |
| command_line_address | u64 | ponteiro identity-mapped ou zero |
| command_line_size | u32 | bytes, incluindo terminador quando presente |
| reserved | bytes | devem ser zero |

Todas as estruturas possuem campo de tamanho próprio quando puderem evoluir. Consumidores devem validar versão, tamanho e limites antes de ler campos opcionais. Campos desconhecidos em versões futuras são ignorados conforme o tamanho declarado.

### Entrada de mapa de memória

Cada entrada contém:

- `base`: endereço físico inicial, u64.
- `length`: comprimento em bytes, u64.
- `type`: enumeração ZenithMemoryType u32.
- `attributes`: bits de atributos u32.
- `reserved`: u64, zero.

Tipos normalizados: Usable, Reserved, BootReclaimable, AcpiReclaimable, AcpiNvs, Mmio, Framebuffer, Kernel, Bootloader, PageTables e BadMemory.

As entradas são ordenadas por endereço físico, não se sobrepõem e cobrem as regiões que o ZBL conhece. Lacunas não devem ser presumidas como RAM utilizável. Regiões não reconhecidas são tratadas como Reserved.

### Entrada de segmento do kernel

Cada entrada informa endereço virtual, endereço físico de backing, tamanho mapeado, flags ELF normalizadas e alinhamento. O kernel usa a lista para reservar seus próprios segmentos no gerenciador físico.

### Framebuffer

Quando GOP estiver disponível, os campos incluem endereço físico, tamanho, largura, altura, pixels por scanline, formato e máscaras de canal quando aplicáveis. A existência do framebuffer não garante que ele esteja mapeado; o kernel deve criar um mapeamento com atributos de cache adequados antes de acessá-lo.

### CPU e firmware

CPU info contém vendor string, family/model/stepping e bitmap versionado de recursos CPUID. O endereço ACPI RSDP é físico. SMBIOS pode ser acrescentado em versão posterior, sem ser requisito de boot v1.

## 4. Tipos e ownership de memória

- Kernel, stack do kernel e page tables ativos: Kernel/Reserved, nunca reclaimáveis.
- BootInfo e arrays temporários: BootReclaimable; permanecem válidos até o kernel copiá-los.
- Código/dados do ZBL: BootReclaimable apenas depois da transferência e quando nenhuma instrução/stack do ZBL estiver em uso.
- ACPI Reclaimable: só pode ser liberada após o kernel copiar e validar as tabelas necessárias.
- ACPI NVS, MMIO, framebuffer e BadMemory: nunca entram no alocador comum.
- Usable: pode ser entregue ao alocador físico após excluir todas as reservas.

O kernel não deve liberar uma região apenas pelo nome do tipo sem validar base, tamanho, alinhamento e sobreposição com reservas próprias.

## 5. Estado da CPU no handoff

No entry point do kernel:

- CPU em long mode x86_64.
- Paging habilitado e CR3 apontando para as tabelas preparadas pelo ZBL.
- Paginação de quatro níveis ativa; LA57 desabilitado.
- Kernel e BootInfo mapeados conforme o contrato.
- Mapeamento identity temporário limitado ao necessário para concluir a inicialização.
- Interrupções mascaráveis desabilitadas (IF=0).
- Direction Flag limpo (DF=0).
- CR0.WP habilitado.
- CR4.PAE habilitado e LA57 desabilitado.
- EFER.LMA ativo e EFER.NXE habilitado (NX é requisito da plataforma inicial).
- GDT válida e segmentos de código/dados de 64 bits instalados.
- RSP aponta para stack virtual do kernel, alinhada a 16 bytes na entrada assembly.
- RDI contém o ponteiro para ZenithBootInfo.
- Nenhum serviço UEFI Boot Services pode ser chamado.

A rotina assembly `_start` é o ponto de entrada real. Ela estabelece os detalhes finais do ambiente e chama a rotina C++ principal segundo a ABI System V AMD64.

## 6. Falhas de boot

O ZBL deve classificar erros em: mídia/arquivo ausente, formato inválido, recurso de CPU ausente, memória insuficiente, falha de alocação, falha de ExitBootServices e falha de preparação de paginação. Antes de existir um logger próprio, a saída de diagnóstico será serial quando disponível e/ou mecanismo de debug do QEMU. Falhas não podem resultar em salto para endereço não validado.

## 7. Fora do contrato v1

- UEFI Runtime Services após ExitBootServices.
- Secure Boot próprio ou gestão de chaves.
- Hibernação e retomada.
- Carregamento de módulos externos.
- Kernel relocável/PIE.
- Boot em BIOS legado.
- Inicialização de múltiplos processadores pelo ZBL; SMP será iniciado pelo kernel.
