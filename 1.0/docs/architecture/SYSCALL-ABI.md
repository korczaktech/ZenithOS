# ABI de chamadas de sistema ZenithOS

## Convenção x86_64 v1.0
A ABI usa `int 0x80`. RAX contém o número da chamada; argumentos futuros usam RDI, RSI, RDX, R10, R8 e R9; o retorno fica em RAX. O stub Assembly salva o contexto, chama o despachante C++ e restaura os registradores com iretq.

O vetor 0x80 tem stub e gate IDT dedicados. O gate atual é DPL 3 (atributo 0xEE), depois da instalação da GDT/TSS e stacks RSP0 por thread na Fase 16. O dispatcher exige que CPL3 esteja associado a um processo válido.

| ID | Chamada | RAX |
|---:|---|---|
| 0 | GetThreadId | ID da thread atual |
| 1 | GetUptimeTicks | ticks do PIT |
| 2 | Yield | 0 ou erro |
| 3 | GetAbiVersion | 0x00010003 |
| 4 | Exit | termina o processo; status em RDI |
| 5 | GetProcessId | PID do processo atual |

Erros: -1 número desconhecido; -2 subsistema não inicializado; -3 privilégio negado; -4 vetor/estado inválido.

## Segurança
DPL 3 só é permitido após a instalação da TSS e de RSP0 confiável para a thread selecionada. A ABI aceita ponteiros de usuário somente em chamadas documentadas. Cada faixa é validada contra o espaço do processo e copiada com segurança; GraphicsPresent copia frames em blocos limitados para o framebuffer informado pelo bootloader. O formato de pixel aceito é o GOP RGB/BGR de 32 bits (formatos 0 e 1).

Números publicados não podem ser reutilizados. Novas chamadas recebem IDs novos; estruturas futuras devem incluir tamanho e versão.
