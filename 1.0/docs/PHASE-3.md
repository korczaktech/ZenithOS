# Fase 3 — Base de baixo nível

**Estado:** implementação e testes automatizados adicionados; validação final depende da execução do GitHub Actions.
**Plataforma:** x86_64, long mode, ABI System V AMD64.
**Linguagens:** C++20 e NASM.

## Objetivo

Transformar os contratos de ABI da Fase 1 em interfaces concretas e testáveis: tipos fundamentais de largura fixa, endereços físicos/virtuais distintos, estruturas de boot versionadas, helpers de registradores e uma prova executável da chamada C++ ↔ Assembly.

## Entregáveis

- include/zenith/types.hpp: tipos inteiros de largura fixa.
- include/zenith/arch/x86_64/address.hpp: tipos distintos para endereços físicos e virtuais, alinhamento e canonicalidade de 48 bits.
- include/zenith/abi/status.hpp: códigos de estado estáveis.
- include/zenith/abi/boot_info.hpp: layouts C++ do ZBP v1, mapa de memória, segmentos, framebuffer e CPU info.
- include/zenith/arch/x86_64/registers.hpp: helpers para RFLAGS, CR0/2/3/4, CR3, INVLPG, CLI/STI e halt.
- kernel/arch/x86_64/abi/call_probe.asm: prova de passagem de argumentos, retorno RAX e preservação de registradores callee-saved.
- kernel/tests/abi/abi_test.cpp: teste executável dos contratos e da chamada real Assembly/C++.
- CMake/CTest integram o teste ao build e à CI.

## Regras implementadas

1. Tipos compartilhados usam largura explícita; ponteiros e usize são de 64 bits na plataforma alvo.
2. Endereços físicos e virtuais não são intercambiáveis implicitamente.
3. Estruturas compartilhadas usam alinhamento explícito e assertions de tamanho/offset.
4. Interfaces Assembly/C++ usam linkage C e não atravessam a fronteira com exceções ou RTTI.
5. A prova segue System V AMD64: argumentos em RDI/RSI/RDX, retorno em RAX e preservação de RBX/RBP/R12–R15.
6. O entry point limpa DF, mantém IF desabilitado e alinha RSP a 16 bytes antes de chamar C++.
7. Instruções privilegiadas são encapsuladas e não executadas pelos testes em user mode.

## Validação

CTest executa abi-contract-and-call-test. O teste verifica tamanhos e layouts ZBP v1, canonicalidade de endereços, alinhamento físico, códigos de estado, passagem de argumentos, retorno e preservação dos registradores callee-saved.

O kernel inclui a mesma rotina Assembly e escreve ZENITH_ABI_PASS ou ZENITH_ABI_FAIL no debug port 0xE9. Isso não representa boot funcional: o ZBL ainda não carrega o ELF.

## Limites

Esta fase não implementa ZBL ELF loader, handoff em execução, IDT/handlers, PMM/VMM, scheduler, syscalls funcionais ou drivers.

## Critérios de aceitação

- [x] Tipos fundamentais e invariantes x86_64.
- [x] Tipos distintos para endereços físicos e virtuais.
- [x] Estruturas ZBP v1 com assertions de layout.
- [x] Helpers de registradores x86_64.
- [x] Chamada C++/Assembly testando argumentos, retorno e callee-saved.
- [x] Testes ABI integrados ao CMake/CTest.
- [ ] Build completo e todos os testes aprovados no GitHub Actions.
