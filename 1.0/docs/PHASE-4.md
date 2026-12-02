# Fase 4 — ZBL (Zenith Boot Loader)

**Escopo:** carregador UEFI x86_64, ELF64 estático e handoff ZBP v1.

## Componentes
- Aplicação UEFI PE32+ em C++20 com ABI Microsoft x64.
- Localização do Simple File System Protocol e leitura de `\\zenith.elf` na raiz da ESP.
- Parser ELF64 little-endian / ET_EXEC / EM_X86_64 com limites de arquivo, overflow, canonicalidade, PT_LOAD, entry point executável, segmentos sobrepostos, imagens dinâmicas e W^X.
- Alocação de páginas, cópia de `p_filesz` e zero-fill de `p_memsz`.
- PML4/PDPT/PD/PT, identity map transitório de 4 GiB com NX e páginas da imagem EFI somente leitura/executáveis, além do mapeamento higher-half W^X dos segmentos.
- Validação de long mode, NX, SSE2 e APIC; coleta inicial de ACPI RSDP, GOP e CPUID.
- ZenithBootInfo v1, mapa de memória normalizado e segmentos carregados.
- ExitBootServices e handoff assembly com CR3, GDT própria, IF=0, DF=0, CR0.WP, EFER.NXE, stack alinhada e BootInfo em RDI.
- Testes host-side positivos e negativos do parser.

## Limites da primeira implementação
Alocações do ZBL e backing pages são limitados a endereços físicos abaixo de 4 GiB. O identity map de 4 GiB é transitório e deve ser removido pelo kernel. O mapa de memória preserva os tipos UEFI conhecidos e trata tipos restantes como Reserved. CPU info inicial registra vendor, family/model/stepping e CPUID leaf 1. Framebuffer é descrito, mas o mapeamento e as máscaras de canal ficam para o kernel.

## Aceitação
A fase só pode ser declarada concluída após build PE32+/ELF64, testes do parser e QEMU/OVMF provar ZBL -> ExitBootServices -> kernel_main.
