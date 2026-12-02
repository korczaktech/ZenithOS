# Fase 9 — Memória dinâmica do kernel

**Estado:** concluída e validada na CI (build, 7 testes CTest, boot QEMU/OVMF e GDB; workflow run #235).
**Plataforma:** x86_64, kernel higher-half, C++20 freestanding.
**Dependências:** Fase 5 (BSS/runtime), Fase 7 (PMM) e Fase 8 (VMM).

## Objetivo

Fornecer um heap funcional para alocações dinâmicas internas do kernel, com alinhamento explícito, reutilização de espaço, coalescência, detecção de liberações inválidas, integridade dos metadados e estatísticas de uso.

## Implementação

- Arena inicial estática de 2 MiB, alinhada a 4 KiB e armazenada em BSS do kernel. O linker/ZBL reserva e zera a região como parte do segmento de memória do kernel.
- Allocator de blocos livres com boundary tags (previous_size), lista duplamente encadeada de blocos livres, divisão de blocos e coalescência nos dois sentidos.
- Alinhamento configurável de 16 a 4096 bytes, restrito a potências de dois.
- Canário de 64 bits após o tamanho solicitado para detectar sobrescritas no limite da alocação.
- Validação do magic dos cabeçalhos, tamanho, estado, tamanho solicitado e encadeamento físico.
- Preenchimento de memória alocada e liberada com padrões de diagnóstico (0xCC e 0xDD).
- Alocação zerada com verificação de overflow na multiplicação.
- Realloc preserva o bloco original quando a nova alocação falha; encolhimento ocorre in-place.
- Liberação de nullptr é aceita; double free, ponteiros interiores/externos e blocos com canário corrompido são rejeitados.
- Estatísticas de capacidade, bytes em uso, bytes livres, pico, alocações ativas, blocos livres, maior bloco livre, falhas, liberações inválidas e eventos de corrupção.
- Validador percorre a arena física e a lista livre, verifica boundary tags, canários, contabilidade e coalescência.
- Autoteste no boot verifica alinhamento, alocação zerada, realloc, preservação dos dados, liberação e ausência de vazamentos.

## API

Header: include/zenith/mm/heap.hpp. Implementação: kernel/mm/heap.cpp.

- initialize(): inicializa a arena uma única vez.
- allocate(size, alignment): aloca bytes com alinhamento solicitado.
- allocate_zeroed(count, size, alignment): aloca e zera um vetor, rejeitando overflow.
- deallocate(pointer): libera bloco válido e tenta coalescer vizinhos.
- reallocate(pointer, new_size): redimensiona preservando conteúdo.
- owns(pointer): valida ownership do ponteiro e canário.
- validate(): executa verificação estrutural integral.
- statistics(): retorna diagnóstico agregado do heap.

A API é explícita. Esta fase não substitui os símbolos C malloc/free nem define operator new/delete; isso evita interpor silenciosamente o heap freestanding no runtime antes de haver contratos de inicialização e falha adequados.

## Testes

Teste host-side: kernel/tests/mm/heap_test.cpp, integrado ao CTest.

Cobertura:
- Inicialização única, metadados iniciais e estatísticas.
- Alinhamentos de 16, 32, 64 e 4096 bytes.
- Alocação zerada e overflow de multiplicação.
- Divisão e coalescência de blocos livres.
- Liberação normal, nullptr, double free e ponteiro interior.
- Realloc crescente, encolhimento e preservação de conteúdo.
- Falha por falta de espaço e contagem de falhas.
- Canário de fim de bloco e registro de corrupção.
- Validação da integridade e contabilidade.

O smoke test QEMU/OVMF exige ZENITH_HEAP_READY e ZENITH_HEAP_SELF_TEST_PASS.

## Limites explícitos desta versão

- Capacidade fixa de 2 MiB; não há crescimento automático nem devolução de páginas ao PMM.
- A arena estática consome 2 MiB da BSS do kernel mesmo quando vazia.
- Single-core e sem locks; o heap não pode ser chamado concorrentemente nem por handlers de interrupção reentrantes.
- Não há slabs por classe de tamanho, per-CPU caches, guard pages por alocação, quarantine, stack traces ou profiling por call site.
- Não há integração automática com malloc/free ou new/delete.
- A API de alocação falha retornando nullptr; não existe exceção ou panic automático.

Esses limites são intencionais e documentados. A expansão page-backed e sincronização pertencem a uma evolução posterior do gerenciamento de memória e da fase de execução.

## Critérios de aceitação

- [x] Arena de heap alinhada e reservada no BSS do kernel.
- [x] Alocação e liberação de blocos de tamanho variável.
- [x] Alinhamento explícito de 16 a 4096 bytes.
- [x] Divisão e coalescência de blocos livres.
- [x] Alocação zerada e realloc com preservação do bloco original em falha.
- [x] Detecção de double free, ponteiros inválidos e corrupção de canário/cabeçalho.
- [x] Estatísticas e validação estrutural.
- [x] Testes host-side integrados ao CTest.
- [x] Autoteste do heap integrado à inicialização do kernel.
- [x] Build e todos os 7 testes CTest aprovados na CI.\n- [x] Boot QEMU/OVMF aprovado com os marcadores do heap.\n- [x] Smoke test GDB aprovado.
