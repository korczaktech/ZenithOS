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
| 6 | SocketOpen | cria socket pertencente ao processo |
| 7 | SocketBind | associa endereço local ao socket |
| 8 | SocketListen | inicia escuta TCP |
| 9 | SocketAccept | aceita conexão TCP |
| 10 | SocketConnect | conecta socket a peer |
| 11 | SocketSend | envia payload validado |
| 12 | SocketReceive | recebe payload para buffer validado |
| 13 | SocketClose | encerra socket |
| 14 | SocketShutdownWrite | encerra somente o envio do socket |
| 15 | GraphicsPresent | apresenta FrameRequest validado no framebuffer ativo |

Erros: -1 número desconhecido; -2 subsistema não inicializado; -3 privilégio negado; -4 vetor/estado inválido.


## GraphicsPresent — FrameRequest v1

RDI aponta para uma estrutura `FrameRequest` no espaço do processo atual:

- `size`: deve ser `sizeof(FrameRequest)` (40 bytes);
- `version`: versão 1;
- `width`, `height`: devem corresponder ao framebuffer inicializado;
- `stride`: deve corresponder ao stride físico do GOP;
- `pixel_format`: 0 (RGB reservado) ou 1 (BGR reservado), igual ao formato do framebuffer;
- `pixels`: ponteiro de user space para valores u64 com ARGB32 nos 32 bits inferiores;
- `pixel_count`: deve ser igual a `stride * height`.

O kernel valida o cabeçalho e cada bloco do buffer de pixels, copia em blocos limitados e converte os 32 bits inferiores para o framebuffer físico de 32 bits. O endereço físico nunca é retornado ao processo. A syscall só funciona quando o bootloader forneceu um framebuffer GOP válido.

## Segurança
DPL 3 só é permitido após a instalação da TSS e de RSP0 confiável para a thread selecionada. A ABI aceita ponteiros de usuário somente em chamadas documentadas. Cada faixa é validada contra o espaço do processo e copiada com segurança; GraphicsPresent copia frames em blocos limitados para o framebuffer informado pelo bootloader. O formato de pixel aceito é o GOP RGB/BGR de 32 bits (formatos 0 e 1).

Números publicados não podem ser reutilizados. Novas chamadas recebem IDs novos; estruturas futuras devem incluir tamanho e versão.


## GraphicsGetInfo — DisplayInfo v1

A syscall 16 copia para o buffer de user space um `DisplayInfo` de 32 bytes contendo tamanho, versão, largura, altura, stride e formato GOP. O kernel valida o buffer de saída antes da cópia. Retorna `NotInitialized` quando o boot não forneceu um framebuffer utilizável. A adição eleva a versão do ABI para 1.4.
