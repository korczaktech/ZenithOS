# Fase 17 — Interface do sistema

**Estado:** implementada; validação automatizada pendente no workflow iniciado pelo commit desta fase.  
**Plataforma:** x86_64 / UEFI, console serial UART 16550 COM1.  
**Dependências:** fases 10–16.

## Objetivo

Entregar a primeira interface operacional do ZenithOS, denominada **Zeus**, com terminal interativo, interpretador de comandos nativos e ciclo básico de sessão.

## Implementação

- Console de texto serial por UART 16550, conectado ao dispositivo COM1 já registrado no ZDF.
- Shell Zeus inicializado depois dos autotestes de boot, scheduler, processos, syscalls e VFS.
- Prompt com identificador de sessão (zeus[n]$).
- Leitura de linha limitada a 127 caracteres, eco de entrada, backspace e submissão por Enter.
- Parser de comando separado do argumento, com tratamento de linhas vazias e espaços entre comando e argumento.
- Comandos nativos:
  - help: lista os comandos disponíveis.
  - clear: envia sequência ANSI para limpar o terminal.
  - uname: informa sistema, arquitetura, firmware e tipo de kernel.
  - version: informa versão, toolchain-base e ABI de syscalls.
  - uptime: apresenta os ticks do temporizador PIT.
  - session: apresenta a sessão ativa e seu principal.
  - logout: encerra a sessão lógica atual e cria uma nova sessão local.
  - echo <texto>: reproduz o argumento.
  - status: apresenta o estado dos subsistemas essenciais.
  - exit: encerra a interface e para a CPU.
- O loop de entrada usa leitura não bloqueante da UART e cede a CPU ao scheduler quando não há caracteres disponíveis.
- O smoke test de boot verifica que o kernel alcançou ZENITH_SHELL_READY.

## Limites conhecidos e segurança

Esta entrega é o console de bootstrap do Zeus, não um desktop nem um terminal de usuário final isolado. O shell ainda executa em Ring 0 porque a Fase 16 não fornece syscalls de leitura/escrita com buffers de usuário, descritores por processo ou copy_from_user/copy_to_user. Por isso, nenhum ponteiro de usuário é aceito e a UART é acessada apenas pelo código do kernel.

Há uma única sessão local sequencial; logout reinicia o identificador da sessão, mas ainda não existe autenticação, múltiplos usuários, histórico persistente, job control, pipes, redirecionamento, execução de ELF por nome ou comandos carregados do VFS. A interface gráfica permanece fora do escopo desta fase inicial e depende de drivers de vídeo/entrada e compositor futuros.

## Critérios de aceitação

1. O boot deve alcançar ZENITH_SHELL_READY depois de todos os autotestes anteriores.
2. A UART deve estar inicializada e registrada antes da entrada no shell.
3. A leitura deve respeitar o limite fixo do buffer e suportar backspace.
4. Os comandos listados devem ter comportamento determinístico e não escrever fora do buffer.
5. O loop ocioso deve devolver execução ao scheduler.
6. Build freestanding, CTest, QEMU/OVMF e GDB devem continuar aprovados.

## Resultado

O shell Zeus inicial está integrado ao fluxo de boot e pode ser usado por um terminal serial conectado à COM1. A validação final depende do resultado do workflow de CI deste commit.
