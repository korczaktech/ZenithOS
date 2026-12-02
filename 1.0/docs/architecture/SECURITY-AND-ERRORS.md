# Segurança, erros e diagnóstico

## 1. Modelo de privilégio

- Ring 0: kernel, HAL e drivers da primeira versão.
- Ring 3: processos e aplicações.
- Transições para Ring 0 ocorrem somente por interrupções/exceções autorizadas e syscalls.
- Páginas do kernel são supervisor-only em todos os espaços de endereço.
- User mode não recebe acesso direto a MMIO, portas de I/O, page tables ou registradores de controle.

## 2. Proteções de memória

- NX habilitado.
- W^X obrigatório.
- CR0.WP habilitado.
- SMEP/SMAP ativados quando suportados e testados.
- Guard pages para stacks e alocações críticas.
- Endereços user validados quanto a canonicality, range, permissão e overflow.
- Copy-in/copy-out protegido para transferir dados entre user e kernel.
- Páginas físicas privilegiadas nunca mapeadas como user.
- ASLR/KASLR não é requisito da primeira implementação; poderá ser acrescentado após carregamento e relocação seguros.

## 3. Validação de syscalls

Cada syscall valida:
- número e versão;
- quantidade e tamanho de argumentos;
- overflow em cálculos de tamanho;
- ponteiros e intervalo completo de memória;
- permissões de leitura/escrita;
- handles, ownership e capabilities;
- estado do objeto e concorrência;
- timeout e cancelamento quando aplicável.

A validação deve evitar TOCTOU: dados mutáveis do usuário são copiados para buffers controlados antes de operações que exijam consistência. O kernel nunca confia em tamanho declarado pelo usuário sem limites.

## 4. Drivers e DMA

Drivers recebem somente recursos registrados. MMIO e DMA são mapeados por APIs do kernel, com validação de intervalo, cache policy e ownership. Hardware não deve receber endereços arbitrários de memória de kernel ou de outros processos. IOMMU é usado quando disponível, mas sua ausência deve ser refletida no nível de isolamento anunciado.

## 5. Status e erros

Interfaces internas retornam status explícito e dados de saída separados. A enumeração de status tem largura fixa e valores estáveis. Erros devem distinguir, no mínimo: argumento inválido, recurso ausente, sem memória, acesso negado, não suportado, ocupado, timeout, I/O falhou, estado inválido e corrupção.

Não usar exceções C++ atravessando fronteiras de subsistema, ABI, interrupção ou syscall. Exceções/RTTI do C++ não são presumidas habilitadas no kernel.

## 6. Panic

Panic é reservado para corrupção interna ou condição na qual continuar possa causar dano maior. O caminho de panic:
1. Desabilita interrupções locais.
2. Evita locks e alocação dinâmica.
3. Captura CPU, RIP, RSP, CR2 quando pertinente e motivo.
4. Em SMP, tenta parar os demais CPUs por mecanismo seguro.
5. Emite diagnóstico mínimo.
6. Entra em halt controlado.

Falhas recuperáveis de usuário, driver ou I/O não devem causar panic global.

## 7. Logging

O logging possui níveis Trace, Debug, Info, Warning, Error e Fatal. Cada registro deve incluir timestamp quando disponível, CPU, subsistema e mensagem/código. No bootstrap, o logger pode usar serial/debugcon; depois pode encaminhar para buffer circular e destinos adicionais.

O logger de interrupção/panic não bloqueia, não aloca memória e não depende do scheduler. Dados sensíveis não devem ser registrados em texto claro.

## 8. Política de confiabilidade

- Corrupção de memória e falhas de segurança são prioridade máxima.
- Toda falha conhecida tem severidade, reprodução e estado documentados.
- Funcionalidade não testada não é declarada suportada.
- O projeto não promete ausência absoluta de bugs; exige evidência de testes e limitações explícitas.
