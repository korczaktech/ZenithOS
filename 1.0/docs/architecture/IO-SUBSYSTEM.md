# Subsistema genérico de I/O

## Camadas

O subsistema de I/O fornece handles de byte-stream para dispositivos. Ele não substitui VFS nem block device:

- VFS trata arquivos, diretórios, mounts e posições de arquivo.
- Block device trata transferência de setores LBA e flush.
- I/O genérico trata fluxos de bytes e operações específicas do dispositivo.

## Contrato de dispositivo

Um dispositivo publica nome estável, contexto opaco, capacidades e callbacks:

- read(context, flags, buffer, size, transferred)
- write(context, flags, buffer, size, transferred)
- control(context, request, argument)
- poll(context, requested_events, ready_events)

Capacidades são declaradas separadamente dos callbacks. O registro rejeita capacidades sem callback correspondente. Nomes são únicos e limitados a 32 bytes.

## Handles

- Até 16 dispositivos registrados e 32 handles globais.
- IDs de handles são monotônicos, não nulos e não reutilizados durante a vida do subsistema.
- Flags: Read, Write e NonBlocking.
- Open valida capacidades e permissões.
- Um dispositivo não pode ser removido enquanto algum handle estiver aberto.
- Close retorna Busy se uma operação estiver em andamento.
- Operações de tamanho zero retornam Success com zero bytes.

## Concorrência e callbacks

A tabela é protegida por spinlock IRQ-safe. Read/write/control/poll fixam o handle incrementando o contador de operações, copiam os callbacks/contexto e soltam o lock antes de executar código do driver. Ao terminar, decrementam o contador. Isso evita manter interrupções desabilitadas durante I/O ou bloquear o registro enquanto um callback executa.

O callback deve retornar a quantidade transferida. Valores acima do solicitado ou transferência parcial acompanhada de erro são tratados como DeviceError. WouldBlock representa ausência momentânea de dados ou capacidade, especialmente para handles NonBlocking.

## Eventos

- Readable: existe dado disponível para leitura.
- Writable: o dispositivo pode aceitar escrita.
- Hangup: o fluxo foi encerrado.
- Error: o dispositivo sinaliza erro.

O driver só pode devolver eventos solicitados pelo chamador.

## Integração

A UART COM1 é exposta como serial0. Sua leitura retorna WouldBlock quando o registrador de recepção está vazio. Poll consulta os bits de status da UART. A escrita reutiliza o driver 16550 existente.

## Limites

A implementação é global ao kernel e single-core. Não oferece descritores por processo, syscalls, filas bloqueantes, TTY/line discipline, buffers genéricos, I/O assíncrono ou DMA. Esses recursos dependem de fases posteriores.
