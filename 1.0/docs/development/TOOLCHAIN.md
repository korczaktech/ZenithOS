# Toolchain e ambiente de desenvolvimento

**Estado:** escolhas de referência da Fase 0.  
**Configuração reproduzível:** será fechada na Fase 2.

## 1. Linguagens

### C++20

Linguagem principal para kernel, bootloader, drivers, serviços e demais componentes nativos que possam ser escritos em C++.

O código de kernel será compilado em ambiente freestanding. Não se deve pressupor a presença de sistema operacional, libc, construtores globais funcionais ou runtime hospedado.

### Assembly x86_64

Usado apenas quando o C++ não expressar diretamente a operação necessária ou quando o contrato da arquitetura exigir controle exato. Casos previstos:

- Entry points e trampolins de boot.
- Stubs de interrupções e exceções.
- Troca de contexto.
- Instruções privilegiadas.
- Operações específicas de registradores e estado da CPU.

O Assembly deverá ser pequeno, revisado e possuir interface documentada com C++.

## 2. Ferramentas de referência

| Ferramenta | Uso |
|---|---|
| Clang/LLVM | compilação C++ e geração de objetos |
| NASM | montagem de código x86_64 |
| LLD | linkedição dos artefatos |
| CMake | descrição do sistema de build |
| Ninja | execução eficiente das tarefas de build |
| QEMU | emulação da máquina-alvo |
| OVMF | firmware UEFI para QEMU |
| GDB | depuração do kernel |
| Git | histórico e revisão de alterações |

Ferramentas e versões serão fixadas em documentação própria da Fase 2 para que outra máquina consiga reproduzir o ambiente.

## 3. Alvos de compilação

- Kernel: alvo freestanding x86_64, artefato ELF64.
- Bootloader: aplicação UEFI x86_64, artefato PE32+.
- Assembly: NASM em modo 64-bit para a plataforma inicial.

Os dois artefatos possuem ambientes de execução e convenções diferentes. Não se deve usar automaticamente as mesmas opções de compilação e linkedição para o ZBL e o kernel.

## 4. Requisitos de compilação do kernel

A configuração final deverá tratar explicitamente:

- Ausência de ambiente hospedeiro.
- Ausência de bibliotecas padrão hospedadas.
- Modelo de código e ABI x86_64.
- Convenção de chamada.
- Layout de seções e script de linker.
- Runtime mínimo necessário.
- Inicialização de dados estáticos.
- Símbolos de diagnóstico.
- Política para exceções, RTTI e stack protector.
- Geração de mapa de linkedição.

Nenhuma flag definitiva é declarada aqui. Elas serão validadas na Fase 2 com um programa mínimo e inspeção dos artefatos.

## 5. Emulação e depuração

QEMU com OVMF será o ambiente inicial de execução. GDB deverá permitir interromper a CPU, inspecionar registradores, memória e símbolos do kernel.

A configuração deverá ser automatizada e versionada, evitando depender de comandos manuais não documentados.

## 6. Critério de ambiente pronto

A Fase 2 só estará concluída quando:

1. Compilador e assembler estiverem instalados e identificados por versão.
2. O kernel mínimo compilar como ELF64 freestanding.
3. O artefato UEFI mínimo compilar como PE32+.
4. Os artefatos puderem ser inspecionados com ferramentas documentadas.
5. QEMU/OVMF iniciarem o fluxo de boot de teste.
6. GDB conseguir conectar e inspecionar o kernel.
7. Um procedimento limpo reproduzir o build a partir do repositório.
