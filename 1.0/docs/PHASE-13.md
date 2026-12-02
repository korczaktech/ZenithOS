# Fase 13 — Entrada e saída (I/O)

**Estado:** concluída e validada pela CI no workflow #323 (build, 13 testes CTest, QEMU/OVMF e GDB).

## Objetivo

Fornecer uma interface uniforme de I/O para o kernel e servir como contrato de base para os serviços de usuário futuros. A camada desacopla consumidores dos detalhes de UART, console e outros dispositivos orientados a fluxo.

## Entregáveis

- [x] API genérica para registrar e remover dispositivos de I/O.
- [x] Abertura e fechamento de handles com permissões de leitura/escrita e modo não bloqueante.
- [x] Operações uniformes de read, write, poll e control.
- [x] Tabelas estáticas limitadas e IDs monotônicos para handles.
- [x] Proteção de concorrência na tabela, sem manter o spinlock durante callbacks do dispositivo.
- [x] Contagem de bytes, handles ativos e falhas.
- [x] Adaptação da UART 16550 existente como dispositivo serial0.
- [x] Autoteste no boot: open, write, poll, leitura não bloqueante sem dados, close e validação de invariantes.
- [x] Testes host-side de registro, duplicidade, permissões, handles inválidos, ciclo de vida, leitura/escrita, poll, control, WouldBlock e estatísticas.
- [x] Build, 13 testes CTest, boot QEMU/OVMF e GDB aprovados na CI (workflow #323).

## API pública

Header: include/zenith/io/io.hpp.

- register_device / unregister_device: ciclo de vida de dispositivos.
- open / close: criação e encerramento de handles.
- read / write: transferência de bytes por callback.
- poll: consulta de eventos Readable, Writable, Hangup e Error.
- control: operação específica do dispositivo.
- validate / statistics: diagnóstico do subsistema.

O registro descreve capacidades e callbacks. O handle armazena permissões e modo NonBlocking. Callbacks recebem o contexto do dispositivo e as flags do handle.

## Integração atual

serial0 adapta a UART 16550 COM1. O callback de leitura é não bloqueante e retorna WouldBlock quando não há bytes disponíveis. A escrita usa a rotina serial já existente. O polling consulta disponibilidade de recepção e capacidade de transmissão.

O autoteste de boot escreve uma mensagem pela API genérica, verifica Writable, confirma WouldBlock quando não há entrada, fecha o handle e verifica as estatísticas.

## Critérios de aceitação

1. Build freestanding sem warnings.
2. Teste de registro rejeita nomes duplicados e descritores inconsistentes.
3. Handles impedem remoção de dispositivo enquanto estiverem abertos.
4. Leitura e escrita respeitam permissões.
5. Operações de tamanho zero terminam com sucesso e zero bytes.
6. poll não retorna eventos fora do conjunto solicitado.
7. Callbacks não são executados com o lock interno da tabela mantido.
8. A UART é acessível pelo mesmo contrato genérico.
9. Smoke test QEMU/OVMF verifica os marcadores do I/O.
10. GDB remoto continua conectando e resolvendo símbolos.

## Limitações conhecidas

- A API é uma camada de I/O de dispositivos orientados a fluxo; o VFS e o contrato de bloco permanecem subsistemas separados.
- A interface ainda é interna ao kernel. A exposição a aplicações Ring 3 depende do ambiente de usuário e da transição de privilégio segura da Fase 16.
- A Fase 15 fornece uma ABI de syscalls interna ao kernel (CPL0); ela ainda não oferece chamadas de I/O acessíveis a aplicações Ring 3.
- Não há descritores por processo nem biblioteca libc.
- Não há terminal com line discipline, eco, edição de linha, TTY virtual ou multiplexação de consoles.
- Não há filas de espera bloqueantes nem wakeups; a leitura serial atual é não bloqueante.
- A API não implementa DMA nem I/O assíncrono.
- O suporte físico limita-se à UART 16550 COM1 já integrada; teclado, mouse, USB, áudio e armazenamento físico pertencem a drivers e fases posteriores.
- Limites atuais: 16 dispositivos e 32 handles globais.
- O callback de escrita da UART herda o limite de timeout da implementação do driver serial.
- O modelo de sincronização foi projetado para o kernel single-core atual; SMP exige evolução dos locks e do ciclo de vida dos dispositivos.

A fase entrega um contrato comum utilizável por consumidores do kernel. Aplicações ainda não podem chamá-lo diretamente; isso depende da Fase 16 e da futura exposição segura dos serviços por syscalls.

## Resultado da validação

- Workflow: [ZenithOS Build #323](https://github.com/korczaktech/ZenithOS/actions/runs/46980749852).
- Build freestanding do kernel e bootloader aprovado.
- CTest: 13/13 testes aprovados, incluindo generic-io-subsystem-test.
- QEMU/OVMF: boot completo; smoke test exigiu ZENITH_IO_READY e ZENITH_IO_SELF_TEST_PASS, validando a integração serial0.
- GDB remoto: conexão e resolução dos símbolos do kernel aprovadas.

A validação comprova a camada genérica de I/O e sua integração com a UART 16550 em QEMU. Não declara suporte a outros controladores físicos.
