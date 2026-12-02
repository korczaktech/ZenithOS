# ABI de chamadas de sistema ZenithOS

## Convenção x86_64 v1.0
A ABI usa `int 0x80`. RAX contém o número da chamada; argumentos futuros usam RDI, RSI, RDX, R10, R8 e R9; o retorno fica em RAX. O stub Assembly salva o contexto, chama o despachante C++ e restaura os registradores com iretq.

O vetor 0x80 tem stub e gate IDT dedicados. O gate é DPL 0 (atributo 0x8E), permitindo validar o caminho pelo kernel e impedindo CPL3.

| ID | Chamada | RAX |
|---:|---|---|
| 0 | GetThreadId | ID da thread atual |
| 1 | GetUptimeTicks | ticks do PIT |
| 2 | Yield | 0 ou erro |
| 3 | GetAbiVersion | 0x00010000 |

Erros: -1 número desconhecido; -2 subsistema não inicializado; -3 privilégio negado; -4 vetor/estado inválido.

## Segurança
DPL 3 só será habilitado depois da instalação de TSS e stack de kernel por thread na Fase 16. Sem isso, a CPU poderia usar uma stack não confiável na transição de CPL. As chamadas atuais não aceitam ponteiros de usuário.

Números publicados não podem ser reutilizados. Novas chamadas recebem IDs novos; estruturas futuras devem incluir tamanho e versão.
