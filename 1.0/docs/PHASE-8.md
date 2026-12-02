# Fase 8 — Gerenciamento de memória virtual (VMM)

**Estado:** concluída e validada na CI (build, 15/15 testes CTest, QEMU/OVMF e GDB; workflow #360, run ID 46988611789).
**Plataforma:** x86_64, long mode, paginação de quatro níveis, NX habilitado.
**Dependências:** Fase 6 (IDT/page fault), Fase 7 (PMM), handoff ZBL v1.

## Objetivo

Fornecer o gerenciador de espaços de endereço e as operações básicas de paginação. O VMM controla as tabelas PML4, PDPT, PD e PT, mantém a região do kernel compartilhada, permite mapeamentos de usuário isolados e atualiza o TLB local quando necessário.

## Implementação

- Paginação x86_64 de quatro níveis: PML4 → PDPT → PD → PT.
- Mapeamentos criados pela API usam páginas de 4 KiB.
- Tradução também reconhece entradas de páginas grandes de 2 MiB e 1 GiB já presentes nas tabelas.
- PML4[510] é reservado para o mapeamento recursivo da própria PML4.
- PML4[0] preserva o identity map supervisor de bootstrap do ZBL (janela inicial de 512 GiB); ele nunca é marcado como user-accessible. Os primeiros 64 KiB são convertidos para PTEs e mantidos não mapeados como null guard.
- PML4[511] mantém a imagem higher-half do kernel compartilhada entre espaços.
- PML4[1..255] é a faixa de mapeamento de usuário, iniciando em 0x0000008000000000 (512 GiB) e terminando antes de 0x0000800000000000.
- Espaços novos recebem cópia das entradas supervisoras PML4[0] e PML4[511], mais a entrada recursiva própria. As tabelas de usuário são independentes.
- Tabelas de páginas novas são alocadas pelo PMM e zeradas antes do uso.
- Operações VMM são serializadas por spinlock com interrupções locais desabilitadas, incluindo alterações de CR3 e da árvore de tabelas; a ordem de locks é VMM → PMM.
- Raízes de espaços privados só são aceitas quando pertencem ao rastreador de page tables do VMM; a raiz inicial do kernel é a única exceção explícita.
- Criação de níveis intermediários em `map_page` é transacional: se uma alocação/resolução falhar, os níveis criados naquela operação são removidos e devolvidos ao PMM.
- O VMM rastreia até 4096 frames de page tables próprios; o limite evita expor essas estruturas em mapeamentos de usuário.
- Nesta versão de bootstrap, as páginas de tabela precisam estar abaixo de 4 GiB, pois o kernel usa o identity map do ZBL para acessar a memória física das tabelas.
- Endereços virtuais são verificados quanto à canonicality de 48 bits e alinhamento.
- Permissões por página: present, writable, user e NX/executable.
- W^X é obrigatório: a API rejeita uma página simultaneamente writable e executable.
- A permissão efetiva é calculada considerando todos os níveis da árvore. RW e US são restrições cumulativas; NX é restrição herdada de qualquer nível.
- INVLPG é executado quando uma página do espaço atualmente ativo é alterada.
- CR3 troca o espaço de endereço ativo.
- Page faults registram CR2, error code e contador. Falhas não recuperáveis continuam fatais e são encaminhadas ao panic do kernel.

## API

Header público: include/zenith/mm/virtual.hpp.

- initialize(boot_root_physical, resolver): registra a PML4 fornecida pelo ZBL, instala o slot recursivo e configura o acesso a tabelas físicas.
- create_address_space(out): cria uma PML4 independente e herda apenas as regiões de bootstrap/kernel compartilhadas.
- destroy_address_space(space): libera tabelas de página privadas do espaço, mas não libera os frames de dados mapeados.
- activate_address_space(space): carrega o endereço físico da PML4 em CR3.
- map_page(space, virtual, physical, permissions): cria níveis intermediários sob demanda e instala um mapeamento de 4 KiB somente em PML4[1..255]; páginas supervisor-only nessa faixa podem ser usadas como guard mappings. A região kernel PML4[511] permanece herdada e imutável por esta API.
- unmap_page(space, virtual, old_physical): remove uma folha de 4 KiB e opcionalmente retorna o frame.
- protect_page(space, virtual, permissions): altera RW/US/NX de uma folha existente.
- translate(space, virtual, physical, permissions): percorre a árvore e calcula o endereço físico, incluindo offsets de páginas de 4 KiB, 2 MiB e 1 GiB.
- is_canonical / is_user_address: validadores de endereços.
- record_page_fault / last_page_fault: diagnóstico de falhas de página.

A API de mapeamento exige que frames de dados estejam alocados pelo PMM. Frames livres e frames de page tables controlados pelo VMM são rejeitados em mapeamentos de usuário. A propriedade dos frames de dados permanece com o chamador: unmap_page e destroy_address_space não os liberam automaticamente.

## Segurança e isolamento

- Mapeamentos de usuário só podem ocupar PML4[1..255].
- A janela identity de bootstrap em PML4[0] e a imagem do kernel em PML4[511] são supervisor-only.
- A entrada recursiva PML4[510] não pode ser usada como região de dados.
- Endereços não canônicos, não alinhados, frames não gerenciáveis e permissões W+X são rejeitados.
- A API não oferece uma função para mapear MMIO nesta fase; os atributos de cache para dispositivos serão tratados junto ao subsistema de drivers.
- Um espaço de usuário não herda os PML4 slots privados de outro espaço.

## Limites explícitos desta versão

- O identity map de bootstrap permanece ativo e supervisor-only. Sua remoção exige uma transição de stack e BootInfo para endereços virtuais permanentes, trabalho posterior.
- O direct physical map não é criado nesta fase.
- Page-table frames acima de 4 GiB não são suportados enquanto o acesso físico depender do identity map inicial.
- Apenas mapeamentos novos de 4 KiB são criados pela API. Huge pages existentes podem ser traduzidas, mas não são criadas, divididas ou removidas pela API.
- Não há PCID, INVPCID, SMP, TLB shootdown remoto, copy-on-write, demand paging, swapping ou reclaim de memória. Os locks atuais só garantem exclusão local no núcleo único.
- A destruição de espaço libera tabelas privadas, não frames de dados mapeados.
- Page faults são diagnosticados e terminam em panic; não há recuperação sob demanda.
- O mapeamento de usuário inicia em 512 GiB para não colidir com o PML4[0] que contém o identity map supervisor legado.

## Testes

Teste host-side: kernel/tests/mm/virtual_test.cpp, integrado ao CTest com adaptadores para CR3 e resolução de endereços físicos.

Cobertura:
- Inicialização única do VMM e validação de canonicality.
- Criação de espaços independentes e herança das entradas kernel/identity.
- Null guard de 64 KiB não mapeado e identity mapping supervisor preservado acima dele.
- Mapeamento, tradução com offset e isolamento entre espaços.
- Tradução de páginas huge de 2 MiB e 1 GiB herdadas, preservando offset e permissões.
- Rejeição de operações de proteção/desmapeamento de huge pages pela API de folhas de 4 KiB.
- Permissões efetivas RW/US/NX e alteração para read-only.
- Rejeição de endereço não canônico, desalinhado, mapeamento duplicado, frame livre, frame de page table e W+X.
- Promoção de permissões U/S nos níveis intermediários ao conceder acesso de usuário.
- Troca de espaço ativo e proteção contra destruição do espaço ativo.
- Rejeição de raiz auto-referenciada forjada que não pertença ao conjunto de page tables rastreadas pelo VMM.
- Falha induzida por exaustão de frames durante a criação de níveis intermediários, confirmando rollback, ausência de mapeamento parcial e recuperação da contabilidade PMM.
- Desmapeamento, destruição e liberação das tabelas privadas.
- Registro de CR2/error code de page faults.
- Smoke test QEMU exige ZENITH_VMM_READY e ZENITH_VMM_SELF_TEST_PASS.

## Critérios de aceitação

- [x] API VMM e paginação x86_64 de quatro níveis integradas.
- [x] Criação e destruição de espaços de endereço.
- [x] Herança das regiões supervisoras do kernel e bootstrap.
- [x] Null guard de 64 KiB, com páginas inferiores removidas da árvore de bootstrap.
- [x] Mapear, desmapear, proteger e traduzir páginas de 4 KiB.
- [x] Reconhecimento de traduções huge-page preexistentes de 2 MiB/1 GiB.
- [x] Permissões user/supervisor, RW, NX e regra W^X.
- [x] Invalidação local de TLB e troca de CR3.
- [x] Diagnóstico inicial de page faults.
- [x] Validação da raiz PML4 e ownership das tabelas privadas.
- [x] Serialização local de operações VMM e rollback de níveis intermediários em falha, exercitados por teste de pressão de memória.
- [x] Testes host-side integrados ao CTest.
- [x] Autoteste de VMM durante o boot.
- [x] Build e todos os testes CTest aprovados na CI.
- [x] Boot QEMU/OVMF aprovado com os marcadores VMM.
