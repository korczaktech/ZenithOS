# Arquitetura de segurança e permissões

## Componentes

O subsistema `zenith::security` fornece identidade e autorização internas ao kernel. Ele é separado dos mecanismos de proteção de memória do processador: a política decide se uma operação deve ser permitida, enquanto CPL e page tables impõem restrições de execução e acesso à memória.

### Principals

O registro é estático e limitado a 32 entradas. Cada principal possui ID, grupo, nível de privilégio, conjunto de capacidades e estado ativo.

- `Kernel` (ID 1): autoridade raiz, única identidade autorizada a criar principals Ring 0 e conceder capacidades administrativas.
- `System` (ID 2): identidade reservada de serviço privilegiado, sem autoridade para administrar o registro.
- `User`: identidade sem capacidades por padrão.

IDs duplicados, zero e a remoção das identidades reservadas são rejeitados.

### Controle de acesso

`SecurityDescriptor` armazena proprietário, grupo, direitos para owner/group/other e capacidades obrigatórias. Os direitos disponíveis são Read, Write, Execute e Control. A política é deny-by-default: principal inexistente, descriptor inválido, direito ausente ou capacidade obrigatória ausente resulta em negação.

O modelo proíbe combinar Write e Execute na mesma classe de direitos. Isso é uma regra de política do ZenithOS e não substitui a proteção W^X das page tables.

### Capabilities

Capacidades são bits explícitos para administrar segurança, processos, memória, dispositivos e filesystem. Conceder ManageSecurity ou SystemAdministration, assim como criar um principal Kernel, é reservado ao principal Kernel. Um delegado com ManageSecurity pode administrar principals e conceder capacidades não administrativas, mas não pode criar outra autoridade administrativa.

### Integração com I/O

Cada `io::Device` possui um descritor de acesso. `open_as(principal_id, name, flags, handle)` verifica os direitos necessários antes de criar o handle. O handle conserva o principal que o abriu.

Read, Write e Control revalidam a ACL em cada operação, incluindo após revogação de capacidade ou remoção do principal. Poll exige direito Read para eventos Readable e Write para Writable, evitando revelar disponibilidade de uma operação não autorizada. A API `open` existente representa acesso interno do principal Kernel.

## Memória e isolamento

O VMM fornece espaços de endereço independentes e page permissions com U/S, NX e W^X. A autorização de software não torna uma página acessível por si só: o processador também precisa permitir o acesso conforme CPL e bits das page tables.

## Estado e limites

- O kernel ainda executa em Ring 0; não existe execução de aplicações em Ring 3 nesta fase.
- Ainda não há TSS/IST, troca de stack entre privilégios ou ABI de syscalls.
- Principals ainda não são associados automaticamente às threads.
- ACLs ainda não são persistidas em arquivos.
- Drivers permanecem código Ring 0 confiável.
- Sincronização atual é single-core.

Essas integrações pertencem às fases 15–16 e às etapas de persistência do VFS/ZenithFS.
