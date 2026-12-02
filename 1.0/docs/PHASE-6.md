# Fase 6 — Interrupções e exceções

**Estado:** implementação integrada; build e boot automatizados ainda precisam de confirmação na CI.
**Plataforma:** x86_64, UEFI, long mode, kernel higher-half.
**Linguagens:** C++20 e NASM.

## Objetivo

Instalar uma infraestrutura inicial de interrupções capaz de receber exceções da CPU, interrupções de hardware e um tick periódico, sem antecipar PMM, VMM, heap, scheduler ou drivers genéricos.

## API pública\n\nO contrato de integração fica em `include/zenith/arch/x86_64/interrupts.hpp`: inicialização, autoteste e leitura do contador PIT.\n\n## Componentes

- IDT x86_64 com 256 entradas, gates interrupt 64-bit, selector de kernel 0x08 e atributos 0x8E.
- Stubs NASM para vetores de exceção 0–31 e IRQs PIC 32–47.
- Normalização da pilha: cada stub fornece vetor e código de erro, inclusive para exceções em que a CPU não empilha código.
- Stub comum preserva registradores gerais, limpa DF, alinha a stack antes da chamada C++ e retorna com IRETQ.
- Despachante C++ separa exceções e IRQs.
- Exceção breakpoint (#BP, vetor 3) tratada como evento recuperável para autoteste; demais exceções terminam em panic com vetor e código de erro.
- PIC 8259 master/slave remapeado para 0x20–0x2F. Somente IRQ0 é habilitada nesta fase; demais IRQs permanecem mascaradas.
- EOI enviado ao controlador após IRQ; verificações de interrupções espúrias IRQ7/IRQ15.
- PIT channel 0 configurado para 100 Hz.
- Contador monotônico de ticks de 64 bits para validação e uso futuro.

## Limites intencionais

- A infraestrutura atual utiliza PIC 8259 e PIT, adequados ao alvo inicial de QEMU/PC compatível. APIC, IOAPIC, MSI/MSI-X e SMP ficam para fases posteriores.
- Somente IRQ0 está habilitada. Teclado, armazenamento e demais dispositivos não possuem handlers nesta fase.
- Não há registro dinâmico de handlers, prioridades, sincronização IRQ-safe, scheduler ou stacks por CPU.
- A tabela IDT é global e compartilhada; a configuração SMP/TSS será feita em fases posteriores.
- Falhas fatais ainda usam debugcon 0xE9 e halt, sem console de produção.

## Testes de aceitação

- [x] IDT e stubs para exceções e vetores IRQ do PIC.
- [x] Preservação de registradores e alinhamento ABI no caminho Assembly → C++.
- [x] Remapeamento PIC e máscara inicial segura.
- [x] PIT configurado para 100 Hz.
- [x] Autoteste de #BP via INT3.
- [x] Autoteste de IRQ0 com pelo menos três ticks.
- [x] Smoke test exige marcadores de inicialização e autoteste.
- [ ] Build, CTest e boot QEMU/OVMF aprovados na CI.
