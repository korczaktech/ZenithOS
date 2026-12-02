# Fase 14 — Segurança e permissões

**Estado:** implementação integrada; validação automatizada pendente da execução da CI.

## Objetivo
Estabelecer identidade de principals, privilégios, capacidades e controle de acesso no kernel, preparando o isolamento de processos e a execução em Ring 3 das fases 15 e 16.

## Entregáveis
- [x] Registro estático de principals com limite explícito e IDs únicos.
- [x] Principals Kernel e System predefinidos; identidade de usuário sem capacidades por padrão.
- [x] Níveis de privilégio x86_64 representados como Kernel (Ring 0) e User (Ring 3).
- [x] Controle de acesso discricionário por proprietário, grupo e demais usuários.
- [x] Verificação de direitos Read, Write, Execute e Control com negação por padrão.
- [x] Capacidades explícitas para administração, processos, memória, dispositivos e filesystem.
- [x] Concessão/revogação de capacidades restrita a actor autorizado.
- [x] Proteção contra remoção do principal Kernel e contra duplicação de IDs.
- [x] Validação de descritores, invariantes do registro e estatísticas de negações.
- [x] Inicialização e autoteste do subsistema durante o boot.
- [x] Testes host-side para ACL, grupos, capacidades, elevação não autorizada, remoção e invariantes.
- [ ] Execução em Ring 3, TSS/IST, troca de privilégio e syscalls: pertencem às fases 15 e 16; ainda não declarados suportados.

## API
Header: `include/zenith/security/security.hpp`.

O registro mantém principals com ID, grupo, nível de privilégio e conjunto de capacidades. `SecurityDescriptor` contém proprietário, grupo, direitos por classe e capacidades obrigatórias. `check_access` aplica a política e nega acesso quando o principal não existe, o descritor é inválido ou os direitos não são concedidos.

## Limites conhecidos
- O kernel atual ainda executa apenas código Ring 0. A fase entrega o modelo de autorização e a base de política, não um ambiente de usuário já executável.
- Principals são metadados internos; não há ainda associação automática entre threads e principals. Isso será conectado ao modelo de processos nas fases 15–16.
- ACLs são estruturas em memória; persistência no ZenithFS e permissões por arquivo serão integradas posteriormente.
- Não há ainda TSS, IST, troca de stack privilegiada ou entrada/saída de Ring 3.
- A proteção de páginas continua baseada no VMM: páginas de usuário usam U/S, NX e regra W^X; o acesso efetivo depende de page tables e CPL, não apenas desta política.
- O subsistema é single-core e usa o spinlock atual. SMP exige revisão de sincronização.
- Não é uma fronteira de segurança para drivers Ring 0: drivers permanecem código privilegiado confiável.

## Critérios de aceitação
1. Build freestanding sem warnings.
2. Registro rejeita IDs inválidos e duplicados.
3. Usuários não podem criar principals, conceder/revogar capacidades ou remover o principal Kernel.
4. Direitos são avaliados por owner/group/other e negação por padrão.
5. Capacidades obrigatórias precisam estar presentes.
6. Estatísticas e invariantes permanecem consistentes.
7. Autoteste de boot confirma inicialização e autorização Kernel.
8. CI executa CTest, QEMU/OVMF e GDB.

## Resultado
A conclusão formal depende de CI verde com build freestanding, 14 testes CTest, smoke test QEMU/OVMF e GDB. A implementação não declara Ring 3 funcional; isso depende das fases seguintes.
