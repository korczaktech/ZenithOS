# Registro de decisões arquiteturais — ZenithOS

As decisões abaixo são a base normativa da Fase 1. Alterações futuras devem registrar motivo, impacto, compatibilidade e plano de migração.

| ID | Decisão | Motivo / consequência |
|---|---|---|
| ADR-0001 | Plataforma inicial x86_64 + UEFI | Base comum para PC moderno e QEMU; BIOS legado fica fora do escopo inicial |
| ADR-0002 | Kernel monolítico modular | Caminho inicial simples e eficiente; módulos mantêm contratos e separação interna |
| ADR-0003 | C++20 + Assembly x86_64 | C++ para lógica de sistema; Assembly restrito a entrada, interrupções, contexto e operações privilegiadas |
| ADR-0004 | ZBL UEFI PE32+ e kernel ELF64 ET_EXEC estático | Separa formato de aplicação UEFI do formato nativo do kernel |
| ADR-0005 | ZBP v1 com ZenithBootInfo versionado | Evita dependência de tipos UEFI no kernel e cria contrato testável |
| ADR-0006 | Kernel higher-half com backing físico alocado pelo ZBL | Permite endereço virtual fixo sem exigir endereço físico fixo de carga |
| ADR-0007 | Paginação de quatro níveis e páginas de 4 KiB | Compatibilidade ampla dentro do x86_64 inicial; páginas grandes são opcionais |
| ADR-0008 | PMM buddy e VMM por espaços de endereço | Suporte a blocos físicos e isolamento virtual com contratos claros |
| ADR-0009 | APIC/IOAPIC como caminho primário de interrupções | Roteamento e SMP adequados à plataforma; PIC fica como compatibilidade |
| ADR-0010 | ABI interna System V AMD64; ABI UEFI Microsoft x64 | Evita mistura de convenções nas fronteiras de firmware e kernel |
| ADR-0011 | Syscall ABI v1.0 via `int 0x80`; `SYSCALL/SYSRET` fica como evolução sujeita a ADR | A implementação atual usa gate DPL 0 e não expõe Ring 3; a transição exige stacks por thread, TSS/GS, validação de argumentos e retorno seguro |
| ADR-0012 | Scheduler preemptivo por prioridade e round-robin por fila | Política inicial compreensível e verificável |
| ADR-0013 | Drivers iniciais em Ring 0 | Simplifica primeira implementação; API do ZDF deve permitir isolamento futuro |
| ADR-0014 | IPC por mensagens; shared memory explícita | Reduz compartilhamento implícito e facilita controle de permissões |
| ADR-0015 | NX, W^X, CR0.WP e isolamento Ring 3 | Proteções fundamentais para separação kernel/user |
| ADR-0016 | ZenithFS separado do VFS | Formato em disco não deve contaminar a interface genérica de arquivos |
| ADR-0017 | UEFI Runtime Services fora da primeira versão | Reduz dependência do firmware depois do handoff |
| ADR-0018 | Sem KASLR na primeira implementação | Exige relocação/entropia robustas; não bloqueia base funcional, mas fica registrado como limitação |

## Mudança de decisão

Uma ADR só pode ser alterada quando:
1. O problema da decisão atual estiver descrito.
2. Alternativas forem comparadas.
3. Impacto em boot, ABI, memória, segurança e compatibilidade for avaliado.
4. Documentos e testes afetados forem identificados.
5. A nova decisão e a migração forem registradas.

Decisões não são imutáveis; são explícitas para evitar divergência silenciosa entre documentos e implementação.
