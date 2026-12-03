# Fase 17 — Interface do sistema

**Estado:** implementação concluída; validação automatizada do commit final pendente.  
**Plataforma:** x86_64 / UEFI, terminal serial UART 16550 COM1.  
**Dependências:** fases 10–16.

## Objetivo

Entregar a primeira interface operacional do ZenithOS, denominada **Zeus**, com terminal, interpretador de comandos nativos, prompt e gerenciamento básico de sessão.

## Arquitetura entregue

- UART 16550 COM1 fornece o transporte de entrada e saída do terminal.
- Zeus inicializa depois dos autotestes de boot, scheduler, processos, syscalls e VFS.
- Prompt textual identifica a sessão ativa (zeus[n]$).
- Buffer de linha fixo de 128 bytes, aceitando até 127 caracteres mais terminador.
- Entrada com eco, Enter, backspace e descarte seguro de caracteres não imprimíveis/fora do limite.
- Parser separa o nome do comando dos argumentos, ignora linhas vazias e espaços antes do comando/argumento.
- Espera de entrada é não bloqueante: quando a UART não tem dados, Zeus cede a CPU ao scheduler.
- logout encerra a sessão lógica corrente e cria a próxima sessão local com identificador incrementado.
- ZENITH_SHELL_READY marca a inicialização do terminal para o teste de boot.

## Comandos nativos

| Comando | Comportamento |
|---|---|
| help | Lista todos os comandos disponíveis |
| clear | Envia sequência ANSI de limpeza do terminal |
| uname | Informa ZenithOS, arquitetura, firmware e kernel |
| version | Informa versão, linguagens-base e ABI de syscalls |
| uptime | Exibe os ticks do PIT |
| session | Exibe o identificador da sessão ativa e principal |
| logout | Encerra a sessão lógica e inicia a próxima |
| echo <texto> | Reproduz os argumentos |
| status | Exibe o estado dos subsistemas essenciais |
| exit | Encerra Zeus e para a CPU |

## Validação automatizada

O script scripts/uefi-smoke.sh inicializa ZBL, kernel e OVMF no QEMU, injeta comandos pelo terminal serial COM1 e verifica as respostas. O roteiro exercita help, uname, version, uptime, session, echo, logout, a criação da sessão seguinte, status, clear e exit. Também exige o marcador ZENITH_SHELL_READY no canal de debug.

A pipeline continua executando os testes anteriores de build freestanding, formato ELF/PE, CTest, boot UEFI/OVMF e depuração GDB.

## Limites conhecidos

Esta é a primeira interface operacional e textual, não um desktop completo.

- O loop de comando ainda reside no kernel (Ring 0). O ABI de syscalls atual não oferece leitura/escrita de console com buffers de usuário e cópia validada entre Ring 3 e Ring 0; por isso o shell não recebe ponteiros arbitrários de processos.
- Existe uma sessão local sequencial, sem autenticação, múltiplos usuários ou isolamento de sessões.
- Ainda não há histórico persistente, job control, pipes, redirecionamento, execução de ELF por caminho ou comandos carregados do VFS.
- A interface gráfica é uma etapa posterior, conforme o roadmap; depende de drivers gráficos/entrada e de um compositor.
- A entrada/saída desta fase depende da UART COM1; teclado e vídeo locais ainda não são interfaces de console suportadas.

Esses limites não são anunciados como recursos disponíveis. A evolução para console de usuário em Ring 3 requer syscalls seguras de console, descritores por processo e rotinas de copyin/copyout; GUI requer suporte gráfico e de entrada.

## Critérios de conclusão

1. Terminal COM1 inicializado e acessível depois do boot.
2. Prompt e leitura de linha limitados, com eco, Enter e backspace.
3. Parser determinístico e comandos nativos implementados.
4. Sessão local identificável e ciclo logout/nova sessão implementado.
5. Espera cooperativa integrada ao scheduler.
6. Teste QEMU exercita os comandos e valida as respostas, não apenas a compilação.
7. Build, CTest, QEMU/OVMF e GDB aprovados no commit final.
8. Documentação e estado do projeto sincronizados.

## Resultado

A interface textual inicial do ZenithOS está implementada como Zeus. A aceitação final depende da aprovação do workflow acionado pelo commit final desta fase.
