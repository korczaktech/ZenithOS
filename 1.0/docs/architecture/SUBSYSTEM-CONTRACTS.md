# Contratos dos subsistemas do ZenithOS

Este documento define fronteiras e dependências. As interfaces de bloco, VFS e ZenithFS v1 estão implementadas; os demais contratos são evoluídos nas fases correspondentes.

## 1. Dependências permitidas

- O código específico x86_64 implementa interfaces exigidas pelo kernel genérico.
- O kernel core não inclui diretamente registradores ou estruturas de firmware; usa HAL e interfaces de arquitetura.
- Drivers dependem do ZDF, HAL e serviços do kernel, não de detalhes privados de outros drivers.
- VFS depende de interfaces de dispositivos de bloco; não depende diretamente de um controlador SATA/NVMe.
- ZenithFS implementa operações do VFS e depende de armazenamento por interface de bloco.
- Serviços de user space usam syscalls e bibliotecas públicas; não acessam estruturas internas do kernel.
- ZIPC fornece IPC para serviços e aplicações; não é uma dependência circular de scheduler.
- ZSF fornece política e primitives de autorização usadas por syscalls, IPC, VFS e ZDF.

## 2. HAL — Hardware Abstraction Layer

A HAL encapsula mecanismos dependentes da plataforma: CPU, controladores de interrupção, temporizadores, barramentos, DMA e mapeamento de MMIO.

Contrato:
- Expor capacidades e limitações detectadas.
- Não fingir que recursos opcionais existem.
- Validar alinhamento, tamanho e tipo de acesso.
- Centralizar leitura/escrita de registradores e operações privilegiadas.
- Fornecer interfaces que possam ser implementadas por outra arquitetura no futuro, sem tornar x86_64 menos correto.
- Não transformar diferenças relevantes de hardware em abstrações ambíguas.

## 3. ZDF — Zenith Driver Framework

Modelo de dispositivo:
1. Descoberta por firmware/barramento.
2. Criação de descrição de dispositivo e recursos.
3. Correspondência com driver.
4. Probe e validação de compatibilidade.
5. Aquisição de recursos (MMIO, I/O, IRQ, DMA).
6. Inicialização e registro das interfaces.
7. Operação e tratamento de eventos.
8. Remoção/desligamento com liberação segura.

Driver deve declarar IDs suportados, dependências, recursos necessários, capacidades e callbacks do ciclo de vida. Falha em probe precisa desfazer recursos já adquiridos. Drivers não podem mapear memória física arbitrária nem tomar posse de recursos já reservados.

Na primeira versão, drivers executam em Ring 0. A API deve evitar dependência direta entre drivers e permitir futura execução isolada em user space.

## 4. VFS e ZenithFS

VFS oferece abstração comum para caminhos, mounts, diretórios, arquivos, metadados e descritores. O objeto de arquivo mantém posição/flags e referência ao objeto subjacente. Operações retornam status explícito e quantidade de bytes transferidos.

Operações conceituais: lookup, create, unlink, rename, open, close, read, write, seek, stat, readdir, mount e unmount.

ZenithFS v1 é um filesystem concreto plugado ao VFS. Usa setores de 512 bytes, superblocos redundantes, dois slots de metadados, CRC32 e atualização copy-on-write com publicação por geração. O contrato de bloco expõe leitura/escrita por LBA, capacidade e flush. O formato e as limitações estão em VFS.md e ZENITHFS-FORMAT.md. Drivers físicos de armazenamento ainda não estão disponíveis; o boot usa RAM disk para o autoteste.

Caminhos são normalizados e traversal fora do mount não é permitido. Permissões são verificadas pelo VFS/ZSF, não pelo driver de bloco.

## 5. ZIPC — Zenith Interprocess Communication

Mensagens tipadas são o mecanismo padrão. Cada endpoint/handle tem dono, permissões e ciclo de vida. Envio/recebimento define limites de tamanho, bloqueio, timeout e comportamento quando o peer encerra.

Memória compartilhada é mecanismo explícito:
- Criada por objeto identificado.
- Mapeada em processos autorizados.
- Permissões de leitura/escrita definidas separadamente.
- Revogação e destruição têm semântica documentada.
- Não transfere automaticamente privilégios de kernel.

Eventos e notificações assíncronas complementam mensagens. ZIPC não deve expor ponteiros de kernel.

## 6. ZSF — Zenith Security Framework

ZSF aplica identidade de processo, credenciais, permissões e capabilities. O princípio padrão é negar quando a autorização não puder ser demonstrada. Cada operação sensível verifica a capability exigida no objeto alvo. Não se confia em identificadores ou ponteiros fornecidos pelo usuário sem validação.

## 7. Processos, threads e scheduler

Processo possui espaço virtual, credenciais/capabilities, tabela de handles e uma ou mais threads. Thread possui estado de CPU, stack, prioridade, estado de execução e vínculo ao processo.

O scheduler inicial é preemptivo, com filas por prioridade e round-robin dentro da mesma prioridade. Threads bloqueadas não ocupam CPU. Operações de bloqueio só são permitidas em contexto apropriado; handlers de interrupção não podem dormir.

Estados mínimos: New, Ready, Running, Blocked, Sleeping, Terminated. Transições inválidas são erros internos.

## 8. Gráficos e framebuffer\n\nO bootloader pode fornecer um framebuffer GOP em BootInfo. O kernel valida endereço físico, tamanho, dimensões, stride e formato antes de publicar o serviço. Aplicações de user space apresentam frames pela syscall GraphicsPresent, com FrameRequest versionado e buffer pertencente ao processo. O kernel valida e copia o conteúdo em blocos limitados; aplicações não recebem acesso direto ao endereço físico do framebuffer. Ausência de GOP mantém o sistema inicializável, mas desabilita apresentação gráfica.\n\n## 9. Syscalls e API de sistema

Syscalls são a fronteira estável entre user space e kernel. Cada chamada possui número, versão, argumentos, regras de validação, erros e semântica de bloqueio. APIs de alto nível ficam em bibliotecas de user space e não expõem estruturas internas do kernel.

## 10. DMA e I/O

Drivers obtêm buffers DMA por API que conhece restrições de endereço, alinhamento, coerência e IOMMU quando disponível. Nunca presumir que endereço virtual de CPU seja endereço físico de DMA. Mapeamentos e ownership de buffer devem ser explícitos. Operações de I/O reportam conclusão, erro e timeout.

## 11. Serviços e boot user space

Depois de memória, interrupções, scheduler, VFS e syscalls estarem operacionais, o kernel inicia o primeiro processo de sistema. Serviços como manager, rede e interface não são inicializados antes de suas dependências. Falha de serviço não deve derrubar kernel, salvo quando for serviço essencial declarado.
