# Fase 4 — ZBL (Zenith Boot Loader)

**Estado:** concluída e validada pela CI em Ubuntu 24.04, QEMU e OVMF.
**Plataforma:** x86_64 UEFI, ELF64 ET_EXEC, paginação de quatro níveis.
**Linguagens:** C++20 e NASM.

## Objetivo

Substituir a aplicação EFI de smoke test por um carregador real que localiza o kernel na ESP, valida o ELF64, carrega seus segmentos, prepara a paginação e entrega o controle ao entry point do Zenith Kernel usando o Zenith Boot Protocol v1.

## Implementação

- Aplicação UEFI PE32+ com ABI Microsoft x64 e entrada `efi_main`.
- Descoberta do Simple File System Protocol e abertura de `\\zenith.elf` na raiz da ESP.
- Leitura do arquivo com limite de 64 MiB.
- Parser ELF64 little-endian, ET_EXEC, EM_X86_64 e cabeçalhos/program headers validados.
- Validação de limites, overflow, endereços canônicos higher-half, alinhamento, segmentos PT_LOAD, sobreposição, entry point executável, ausência de PT_DYNAMIC/PT_INTERP e política W^X.
- Limite de 256 MiB por segmento carregado.
- Alocação de backing pages abaixo de 4 GiB, cópia de `p_filesz` e zero-fill até `p_memsz`.
- Tabelas PML4/PDPT/PD/PT, identity map transitório de 4 GiB com NX e páginas da imagem EFI somente leitura/executáveis.
- Mapeamento higher-half dos segmentos do kernel com permissões ELF e W^X.
- Validação de long mode, NX, SSE2 e APIC por CPUID.
- Coleta inicial de CPU, ACPI RSDP e GOP framebuffer.
- Construção de ZenithBootInfo v1, mapa de memória e lista de segmentos em páginas LoaderData alocadas explicitamente abaixo de 4 GiB, garantindo que os ponteiros permaneçam acessíveis pelo identity map temporário; o kernel valida magic, versão, tamanho, mapa e descritores de segmentos na entrada.
- Buffer de mapa UEFI de 1 MiB e limite explícito de 4096 entradas normalizadas; contagens acima do limite são rejeitadas antes de copiar para o array de destino.
- Captura do mapa UEFI final e chamada de ExitBootServices com até três tentativas de mapa/chave.
- GDT própria com descritores já marcados como accessed; rejeição de CPUs com LA57 ativo; habilitação de EFER.NXE antes de ativar as page tables que contêm bits NX; CR0.WP e CR4.PAE; troca antecipada para a stack de handoff identity-mapped abaixo de 4 GiB antes de ativar CR3; recarga de CS/DS/ES/SS, IF=0, DF=0 e BootInfo em RDI.
- Handoff NASM para o entry point ELF do kernel.

## Testes e evidências

- Teste host-side do parser ELF com imagens válidas e inválidas.
- Teste de contratos ABI e chamada C++/Assembly.
- Validação dos formatos ELF64 e PE32+.
- Smoke test QEMU/OVMF exige os marcadores `ZENITH_ZBL_HANDOFF`, `ZENITH_BOOTINFO_PASS`, `ZENITH_ABI_PASS` e `ZENITH_KERNEL_ENTRY_READY`.
- GitHub Actions executa build, 3 testes CTest, boot completo em OVMF/QEMU, teste GDB e upload dos artefatos.

## Limites conhecidos

- Todas as alocações do ZBL usadas durante o handoff são limitadas a endereços abaixo de 4 GiB. O mapa UEFI aceita até 4096 descritores normalizados; buffers maiores ou mapas que excedam o limite fazem o boot falhar de forma controlada.
- O identity map transitório cobre os primeiros 4 GiB; o kernel deve removê-lo durante seu bootstrap.
- A memória do kernel é identificada também pela lista `KernelSegment`; o kernel deve reservar esses intervalos antes de liberar memória BootReclaimable.
- CPU info registra vendor, family/model/stepping e CPUID leaf 1. O framebuffer GOP é descrito, mas seu mapeamento e máscaras de canal ficam para a inicialização do kernel.
- O ZBL não implementa Secure Boot próprio, BIOS legado, kernel PIE, módulos, SMP, TSS/IDT próprios ou UEFI Runtime Services após ExitBootServices.

## Critérios de aceitação

- [x] Aplicação EFI PE32+ funcional.
- [x] Localização e leitura do kernel na ESP.
- [x] Parser ELF64 com validação de limites e segurança.
- [x] Carregamento de PT_LOAD, zero-fill e permissões.
- [x] Tabelas de páginas e mapeamento higher-half.
- [x] ZenithBootInfo v1 e mapa de memória entregues e validados no entry do kernel.
- [x] ExitBootServices sem chamadas posteriores a Boot Services.
- [x] GDT, estado de CPU, stack e handoff ABI.
- [x] Testes ELF, ABI e formatos integrados ao CTest.
- [x] QEMU/OVMF alcança `kernel_main` e passa no teste ABI.
- [x] GitHub Actions verde.
