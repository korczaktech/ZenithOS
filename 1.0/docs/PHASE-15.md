# Fase 15 — Sistema de chamadas (Syscalls)

**Estado:** concluída. A implementação foi validada no workflow #351; a documentação e o registro de integração foram sincronizados e validados no workflow #352.

## ABI x86_64 v1.0
- Entrada: `int 0x80`.
- Número da chamada: RAX.
- Argumentos reservados para evolução: RDI, RSI, RDX, R10, R8 e R9.
- Retorno: RAX.
- Gate IDT dedicado, DPL 0 nesta fase.
- Versão major 1, minor 0; GetAbiVersion retorna `0x00010000`.

| ID | Chamada | Resultado |
|---:|---|---|
| 0 | GetThreadId | ID da thread atual |
| 1 | GetUptimeTicks | ticks do PIT |
| 2 | Yield | cede execução ao scheduler |
| 3 | GetAbiVersion | versão da ABI |

Erros em RAX: -1 InvalidNumber, -2 NotInitialized, -3 PermissionDenied, -4 InvalidState.

## Entregáveis
- [x] Header e tabela de números versionada.
- [x] Despachante C++ com validação de vetor e CPL.
- [x] Stub Assembly dedicado para 0x80.
- [x] Gate DPL 0, bloqueando entrada CPL3 insegura.
- [x] Integração com scheduler e temporizador.
- [x] Estatísticas de chamadas, negações e números inválidos.
- [x] Testes host-side dos caminhos válidos e inválidos.
- [x] Autoteste de boot via instrução int 0x80.
- [x] Build freestanding aprovado.
- [x] 15/15 testes CTest aprovados.
- [x] Boot QEMU/OVMF e autoteste int 0x80 aprovados.
- [x] GDB remoto aprovado.

## Limites
Ring 3 não pode invocar syscalls nesta fase. TSS/IST e stack de kernel por thread ainda não existem. A ABI atual não aceita ponteiros e não oferece acesso a arquivos/I/O em user space. A Fase 16 implementará o contexto de usuário e a transição de privilégio segura.

## Evidência de validação

- [Workflow #351 — implementação e CI](https://github.com/korczaktech/ZenithOS/actions/runs/46984685760).
- [Workflow #352 — documentação e integração](https://github.com/korczaktech/ZenithOS/actions/runs/46984954998).
- Build freestanding e validação dos formatos ELF/PE aprovados.
- CTest: 15/15 testes aprovados, incluindo syscall-abi-and-dispatch-test.
- QEMU/OVMF: smoke test confirmou ZBL, kernel, inicialização do subsistema e execução das syscalls pelo vetor 0x80.
- GDB remoto: conexão e resolução de símbolos aprovadas.

A ABI v1.0 está validada como interface interna do kernel. A entrada CPL3 e serviços com ponteiros de usuário permanecem deliberadamente desabilitados até a Fase 16.
