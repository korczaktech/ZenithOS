# Fase 14 — Segurança e permissões

**Estado:** concluída e validada pela CI no workflow #347 (build, 14 testes CTest, QEMU/OVMF e GDB).

## Objetivo

Estabelecer identidades internas, privilégios, capacidades e controle de acesso no kernel. A fase entrega a política de segurança e sua aplicação efetiva à camada genérica de I/O, usando os espaços de endereço e as proteções de página introduzidos na Fase 8.

## Entregáveis

- [x] Registro estático de principals com limite de 32 entradas e IDs únicos.
- [x] Principals Kernel e System predefinidos; usuários começam sem capacidades.
- [x] Níveis de privilégio Kernel (Ring 0) e User (Ring 3) representados na identidade.
- [x] Controle de acesso discricionário por proprietário, grupo e demais usuários.
- [x] Direitos Read, Write, Execute e Control com negação por padrão.
- [x] Capacidades para administração, processos, memória, dispositivos e filesystem.
- [x] Concessão/revogação de capacidades com autoridade restrita.
- [x] Somente o principal Kernel pode criar identidades Ring 0 ou conceder ManageSecurity/SystemAdministration.
- [x] Proteção dos principals Kernel/System contra remoção e proteção do Kernel contra revogação de capacidades.
- [x] Validação de descritores, invariantes e estatísticas de negações.
- [x] ACLs aplicadas aos dispositivos de I/O por `open_as`.
- [x] Handles vinculados ao principal que os abriu; direitos revalidados em read, write e control.
- [x] Poll impede observar eventos Readable/Writable sem o direito correspondente.
- [x] Inicialização e autoteste durante o boot.
- [x] Testes host-side para ACL, grupos, capacidades, tentativas de elevação, ciclo de vida e integração com I/O.
- [x] Build freestanding, 14/14 testes CTest, boot QEMU/OVMF e GDB aprovados (workflow #347).

## API

Header principal: `include/zenith/security/security.hpp`.

- `initialize`: inicializa o registro de principals Kernel e System.
- `create_principal` / `destroy_principal`: ciclo de vida de identidades.
- `grant_capability` / `revoke_capability`: administração de capacidades.
- `SecurityDescriptor`: proprietário, grupo, direitos owner/group/other e capacidades obrigatórias.
- `check_access`: aplica a política DAC e os requisitos de capacidades.
- `validate` / `statistics`: valida invariantes e expõe contadores.

A camada I/O usa `Device::access` e `open_as(principal_id, ...)`. A identidade é guardada no handle e a autorização é revalidada durante as operações, portanto revogar uma capacidade ou remover um principal invalida o acesso em handles já abertos.

## Proteção de memória

O VMM da Fase 8 fornece page tables independentes por espaço de endereço, bit U/S, NX e regra W^X. O subsistema de segurança utiliza essa base, mas não substitui as verificações de hardware: o privilégio efetivo de uma instrução depende do CPL e das page tables ativas.

## Limites conhecidos

- A política de principals continua independente do CPL efetivo. A Fase 16 associa cada processo a um principal User e executa suas threads em Ring 3; a enumeração de privilégio, isoladamente, não substitui a validação do hardware.
- Na conclusão da Fase 14, TSS, IST, troca de stack privilegiada e entrada/saída Ring 3 ainda não estavam implementados. A Fase 16 adiciona GDT/TSS, RSP0 por thread, entrada Ring 3 e habilita o gate int 0x80 em DPL 3 após preparar a stack privilegiada.
- A Fase 16 associa processos a principals User; kernel threads sem processo continuam usando o principal Kernel/System conforme o caminho de execução.
- ACLs são mantidas em memória. Persistência e permissões de arquivos no VFS/ZenithFS serão integradas em etapa posterior.
- A proteção de drivers Ring 0 não é isolada: drivers continuam código privilegiado confiável.
- O modelo de sincronização permanece single-core; SMP exige revisão dos locks e do ciclo de vida dos principals.

## Critérios de aceitação

1. Build freestanding sem warnings.
2. Registro rejeita IDs inválidos e duplicados.
3. Usuários e serviços não autorizados não conseguem criar identidades privilegiadas ou capacidades administrativas.
4. Direitos owner/group/other e capacidades são aplicados com negação por padrão.
5. Handles I/O respeitam ACLs e revalidam permissões durante operações.
6. Estatísticas e invariantes permanecem consistentes.
7. Autoteste de boot confirma inicialização e autorização.
8. CI executa build, CTest, QEMU/OVMF e GDB.

## Resultado da validação

- Workflow: [ZenithOS Build #347](https://github.com/korczaktech/ZenithOS/actions/runs/46982777805).
- Build freestanding e formatos ELF/PE aprovados.
- CTest: 14/14 testes aprovados, incluindo Zenith security policy e generic I/O.
- QEMU/OVMF: ZBL, kernel, autoteste de segurança, VFS, I/O e scheduler alcançaram os marcadores de sucesso do smoke test.
- GDB remoto: conexão e resolução dos símbolos aprovadas.

A fase entrega a política de autorização e sua integração com dispositivos I/O. Não declara execução Ring 3, TSS/IST, isolamento de drivers ou permissões persistentes de arquivos como suportados.
