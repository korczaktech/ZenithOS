# Interrupções e exceções x86_64

## 1. Objetivos

O subsistema de interrupções recebe exceções síncronas da CPU e eventos assíncronos de dispositivos/timers. Ele deve normalizar o contexto, identificar a origem, executar trabalho urgente mínimo e encaminhar tarefas demoradas para contexto apropriado.

## 2. IDT e exceções

O kernel instala uma IDT própria de 256 entradas antes de habilitar interrupções. Todos os vetores têm stubs NASM dedicados, inclusive os vetores ainda sem handler funcional; vetores desconhecidos terminam em panic, evitando descritores nulos e triple fault por ausência de gate. Vetores 0–31 são reservados para exceções arquiteturais. Cada stub normaliza a moldura de interrupção, incluindo a diferença entre exceções que a CPU acompanha ou não com código de erro.

Estado implementado nesta fase:
- Todas as exceções 0–31 possuem stubs com normalização do frame e código de erro conforme a arquitetura.
- #BP é recuperável para autoteste; exceções fatais seguem para panic com vetor e error code.
- #PF registra CR2 e error code antes do panic.
- TSS e IST para #DF, NMI e #MC ainda não estão configuradas. Stacks IST dedicadas são um requisito futuro e não devem ser consideradas disponíveis nesta versão.

A rotina comum de exceção não deve tentar continuar após falha irrecuperável. Na implementação atual, somente #BP é recuperável para autoteste; #PF registra CR2 e error code e segue para panic. Page fault só poderá ser recuperável quando uma política de memória válida reconhecer a condição. O vetor 255 é reservado para spurious APIC e retorna sem EOI.

## 3. Mapa de vetores

| Vetores | Uso |
|---|---|
| 0–31 | Exceções da CPU |
| 32–47 | Faixa legada reservada para compatibilidade PIC |
| 48–207 | Interrupções de dispositivos alocadas dinamicamente |
| 208–223 | Reservados para uso interno do kernel |
| 224–239 | IPIs entre processadores |
| 240–254 | Reservados para APIC, timer e expansão |
| 255 | Vetor spurious |

A alocação de vetor é centralizada. Dois dispositivos não podem receber o mesmo vetor sem compartilhamento explicitamente suportado.

## 4. Controladores

APIC local e IOAPIC são o caminho primário. A descoberta é feita por ACPI MADT. PIC legado permanece mascarado após a configuração APIC; compatibilidade PIC só será usada se a plataforma de teste exigir fallback documentado.

O Local APIC fornece entrega local, timer e IPIs. O IOAPIC roteia IRQs externas conforme suas entradas e polaridade/trigger informados pela plataforma. MSI/MSI-X será habilitado apenas quando o driver e o dispositivo suportarem.

## 5. Regras dos handlers

- O handler de topo executa o mínimo necessário.
- Não bloquear, dormir ou aguardar I/O demorado.
- Não alocar memória de forma bloqueante.
- Não chamar código que possa esperar por lock incompatível com contexto de interrupção.
- Transferir trabalho demorado para worker/deferred work.
- Reconhecer a interrupção no controlador correto e emitir EOI quando aplicável.
- Interrupções espúrias são detectadas e tratadas sem corromper estado.
- O estado compartilhado com thread normal usa primitivas interrupt-safe.

## 6. TSS e stacks

Cada CPU possui TSS própria e kernel stack associada a transições para Ring 0. IST fornece stacks dedicadas para double fault, NMI e machine check. Stacks críticas devem ter guard pages quando possível.

## 7. Habilitação de interrupções

IF permanece desabilitado durante boot inicial. O kernel só habilita interrupções depois de IDT, handlers, controlador, stacks e estado de sincronização estarem prontos. A ativação é gradual e documentada.

## 8. SMP e IPI

Vetores IPI são reservados para:
- TLB shootdown.
- Reschedule.
- Stop/fatal rendezvous.
- Call function entre CPUs.

O protocolo de IPI precisa garantir publicação de dados e confirmação antes de liberar recursos dependentes. Inicialização AP por INIT/SIPI será responsabilidade do kernel em fase posterior.

## 9. Timer

O timer do Local APIC é a referência inicial de preempção. TSC deadline pode ser usado quando suportado e configurado. PIT/HPET podem servir como fontes auxiliares de calibração ou fallback. O subsistema de tempo separa relógio monotônico de relógio civil.

## 10. Diagnóstico e testes

Toda exceção fatal gera diagnóstico mínimo e consistente. Testes devem provocar exceções controladas em ambiente isolado, validar códigos de erro, confirmar EOI, detectar deadlocks de handler e verificar TLB shootdown sob múltiplos CPUs.


## 11. Implementação atual do ZenithOS

A implementação funcional nesta etapa ainda usa o PIC 8259 remapeado para os vetores 32–47 e o PIT em 100 Hz. O IRQ0 incrementa o contador monotônico de ticks, envia EOI ao PIC mestre e entrega o frame de interrupção ao scheduler. O vetor 48 é reservado como interrupção de software de Ring 0 para yield voluntário; não é um vetor de dispositivo.

O frame comum contém os registradores gerais, vetor, código de erro e o estado RIP/CS/RFLAGS/RSP/SS. Em long mode, a CPU salva SS:RSP incondicionalmente; o contexto sintético de uma nova thread também precisa fornecer esses dois campos. O dispatcher retorna o frame que deve ser restaurado pelo epílogo Assembly, permitindo trocar de kernel thread sem abandonar o caminho comum de interrupção.

APIC, IOAPIC, TSS/IST dedicadas e SMP continuam como objetivos arquiteturais futuros; não são declarados como implementados nesta fase.
