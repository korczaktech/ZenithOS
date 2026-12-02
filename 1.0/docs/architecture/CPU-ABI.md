# CPU, ABI e convenções de chamada

## 1. ABIs distintas

O ZenithOS possui duas fronteiras diferentes:

- **ZBL ↔ UEFI:** ABI UEFI x64, baseada na convenção Microsoft x64. Chamadas a serviços e protocolos UEFI devem respeitar essa ABI.
- **ZBL → Kernel:** ABI System V AMD64 definida pelo Zenith Boot Protocol.
- **Kernel interno:** System V AMD64 para interfaces C/C++ e Assembly, com contratos explícitos para rotinas especiais.
- **User space → Kernel:** ABI de syscalls própria, baseada na instrução SYSCALL, descrita neste documento.

Não misturar convenções de chamada em uma mesma interface. Funções chamadas por firmware precisam usar a convenção correta mesmo quando compiladas em C++.

## 2. Entrada do kernel

O símbolo de entrada é `_start`, implementado em Assembly. O ZBL salta para ele com:

| Registrador/estado | Valor |
|---|---|
| RDI | ponteiro virtual identity-mapped para ZenithBootInfo v1 |
| RSP | stack virtual do kernel, alinhada a 16 bytes |
| CR3 | page tables finais fornecidas pelo ZBL |
| CR0.WP | habilitado |
| IF | 0 |
| DF | 0 |
| Modo | long mode, paging ativo |
| GDT | GDT válida de 64 bits |

A rotina `_start` não é uma função C++ comum. Ela preserva RDI, alinha RSP, zera BSS, inicializa CR0/CR4 e o estado x87/SSE, então chama `kernel_main` usando a ABI System V AMD64. `kernel_main` valida magic, versão, tamanhos, mapa de memória e segmentos antes de usá-los.

## 3. Regras C++/Assembly

- Símbolos expostos ao Assembly usam linkage C explícito.
- Estruturas compartilhadas possuem layout documentado, tipos de largura fixa e assertions de tamanho/alinhamento na implementação.
- Não atravessar fronteiras de ABI com exceções C++, RTTI, objetos com destrutores implícitos ou tipos de biblioteca padrão.
- Não depender de alocação dinâmica durante bootstrap.
- Assembly preserva registradores callee-saved conforme a ABI aplicável.
- Rotinas de interrupção e troca de contexto usam contratos próprios e não fingem ser chamadas C comuns.
- Red zone desabilitada no kernel: interrupções podem ocorrer usando a stack corrente.
- Stack alignment deve ser mantida antes de cada chamada C/C++.
- Direction Flag deve estar limpo em entradas C/C++.

## 4. Estado inicial de FPU/SIMD

O kernel não presume estado de FPU/SIMD inicializado pelo firmware. No bootstrap inicial, CR0.EM e CR0.TS são limpos, CR0.MP e CR0.NE são definidos, CR4.OSFXSR e CR4.OSXMMEXCPT são habilitados, FNINIT prepara x87 e MXCSR recebe 0x1F80. CR4.OSXSAVE permanece desligado. Código do bootstrap é compilado sem geração automática de MMX/SSE/SSE2; o estado por thread e XSAVE serão definidos nas fases de CPU/scheduler.

SSE2 é requisito da plataforma inicial. AVX, AVX2 e extensões posteriores são opcionais e só podem ser usadas após verificar CPUID e habilitar o estado correspondente em XCR0.

## 5. Syscall ABI v1

A instrução SYSCALL é o mecanismo inicial de entrada em kernel. O número da chamada fica em RAX; argumentos inteiros/pointers são passados nesta ordem:

| Argumento | Registrador |
|---|---|
| Número da syscall | RAX |
| 1 | RDI |
| 2 | RSI |
| 3 | RDX |
| 4 | R10 |
| 5 | R8 |
| 6 | R9 |

Retorno: RAX contém resultado ou código de erro tipado. RCX e R11 são clobbered pela instrução SYSCALL. A interface não depende de valores preservados nesses registradores.

O handler configura MSRs STAR, LSTAR e FMASK durante a inicialização da CPU, valida número, quantidade de argumentos, permissões e todos os ponteiros user. Ponteiros nunca são desreferenciados diretamente sem validação e mecanismo seguro de cópia. A syscall não aceita ponteiros para objetos de kernel.

A entrada SYSCALL não troca stack automaticamente. O stub usa `swapgs` e dados por CPU em GS para obter a kernel stack atual, preserva o contexto necessário e garante que a transição de retorno não permita endereço não canônico ou retorno inseguro. TSS.RSP0 é mantido para transições de privilégio feitas por gates de interrupção/exceção; não é uma troca automática de stack da instrução SYSCALL. SYSRETQ só é usado quando o contexto atende aos requisitos; caso contrário, usa-se retorno seguro por IRETQ.

A numeração das syscalls é estável e versionada. Números não reutilizados recebem estado reservado/deprecated. Estruturas passadas por ponteiro contêm size/version quando puderem evoluir.

## 6. Context switch

O contrato de troca de contexto preserva todo estado necessário para retomar a thread com semântica correta: registradores gerais, RIP, RSP, RFLAGS, seletores/estado de segmento pertinente, FS/GS base quando aplicável e estado FPU/SIMD habilitado.

A implementação distingue:
- Troca voluntária em contexto de kernel.
- Preempção por interrupção.
- Entrada/saída de user mode.
- Mudança de espaço de endereço.

O scheduler não pode liberar stack ou estrutura de thread enquanto ainda estiver executando nela.

## 7. Atomics e memória

Operações concorrentes usam atomics C++ com ordenação explícita. `volatile` não substitui sincronização. Locks devem declarar se podem ser usados em contexto de interrupção, se podem dormir e quais locks podem ser adquiridos em conjunto. Barreiras de memória e instruções específicas são encapsuladas.

## 8. Implementação da ABI v1

Os contratos básicos estão implementados em include/zenith/abi/ e include/zenith/arch/x86_64/. Tipos compartilhados têm largura fixa e as estruturas ZBP v1 possuem static_assert de tamanho e offsets. A rotina zenith_abi_self_test em NASM chama uma função C++ externa, valida argumentos/retorno e verifica preservação de RBX, RBP e R12–R15. O teste nativo é executado pelo CTest e a mesma rotina é incluída no kernel.

O entry point _start preserva o BootInfo, limpa BSS, prepara CR0/CR4 e x87/SSE, mantém IF=0 e DF=0 e alinha RSP a 16 bytes antes de chamar C++. O kernel executa .preinit_array e .init_array; as primitivas freestanding de memória estão em kernel/runtime/memory.cpp. O fluxo completo é validado por QEMU/OVMF.

## 9. Compilação

As flags exatas serão fixadas na Fase 2. Requisitos arquiteturais para o kernel: target x86_64-elf, freestanding, sem red zone, sem dependência de hosted runtime e com geração de símbolos/mapa para depuração. A configuração de stack protector, exceções, RTTI, builtins e suporte a atomics será decidida e testada antes de habilitar cada recurso.
