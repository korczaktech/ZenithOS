# Arquitetura geral do ZenithOS

**Estado:** arquitetura de alto nível aprovada para orientar a Fase 1.  
**Plataforma inicial:** x86_64 + UEFI.  
**Kernel:** monolítico modular.  
**Implementação:** C++20 e Assembly x86_64.

## 1. Visão em camadas

```text
                 Aplicações de usuário
                          |
                 Bibliotecas de usuário
                          |
                  ABI de sistema / Syscalls
                          |
+---------------------------------------------------+
|                  ZENITH KERNEL                    |
|                                                   |
|  Processos e threads       Escalonador            |
|  Memória física/virtual    Interrupções/exceções  |
|  VFS / ZenithFS            ZIPC                   |
|  Segurança (ZSF)           Gerência de recursos   |
|  Subsistemas de dispositivos e drivers (ZDF)      |
|                                                   |
+--------------------------+------------------------+
                           |
                 HAL / código de arquitetura
                           |
                 Hardware x86_64
```

O ZBL executa antes do kernel. Ele prepara o ambiente de boot e entrega o controle ao ponto de entrada do kernel. Não é uma camada de serviços em execução contínua.

## 2. Componentes

### ZBL — Zenith Boot Loader

Aplicação UEFI no formato PE32+. Responsabilidades previstas:

- Ser carregado pelo firmware UEFI.
- Validar os artefatos de boot.
- Obter mapa de memória e informações de plataforma.
- Carregar o kernel ELF64 e seus segmentos.
- Preparar a estrutura de informações de boot.
- Definir os requisitos de estado da CPU para a transferência.
- Encerrar serviços de boot UEFI no momento correto.
- Transferir o controle ao entry point do kernel.

O protocolo de handoff será especificado na Fase 1 antes de qualquer implementação.

### ZK — Zenith Kernel

Kernel monolítico modular. Os subsistemas essenciais compartilham o espaço privilegiado do kernel, mas mantêm limites de responsabilidade e interfaces internas explícitas.

Responsabilidades previstas:

- Inicialização da CPU e do ambiente de execução.
- Tratamento de exceções e interrupções.
- Gerenciamento de memória física e virtual.
- Alocação de memória do kernel.
- Threads, processos e escalonamento.
- Syscalls e transição entre níveis de privilégio.
- Sincronização e IPC.
- Gerenciamento de dispositivos.
- VFS e armazenamento.
- Segurança e auditoria.

### HAL — Hardware Abstraction Layer

Conjunto de interfaces que separa subsistemas genéricos de mecanismos específicos de x86_64. A HAL não deve esconder diferenças que afetem correção ou segurança.

### ZDF — Zenith Driver Framework

Define descoberta, registro, inicialização, interrupções, ciclo de vida, recursos e comunicação dos drivers com o kernel.

### ZenithFS e VFS

O VFS define a interface comum de arquivos. ZenithFS implementa o formato nativo. O formato em disco e as regras de recuperação serão especificados antes da implementação.

### ZIPC

Define mecanismos de comunicação e sincronização entre processos. O desenho deverá diferenciar mensagens, eventos e memória compartilhada.

### ZSF

Define identidade, permissões, isolamento, controle de acesso e auditoria.

## 3. Fronteiras de privilégio

O kernel executa em Ring 0. Aplicações e serviços isoláveis deverão executar em Ring 3 quando o subsistema de processos estiver disponível.

Acesso a hardware, memória de kernel e operações privilegiadas deve ocorrer por interfaces controladas. Aplicações não recebem acesso irrestrito a portas de I/O, registradores de controle ou memória física.

## 4. Fluxo de inicialização previsto

1. Firmware UEFI seleciona e inicia o ZBL.
2. ZBL valida e carrega o kernel ELF64.
3. ZBL constrói as informações de boot definidas pelo projeto.
4. ZBL prepara o estado de CPU exigido pelo contrato de entrada.
5. ZBL encerra serviços UEFI quando necessário.
6. ZBL transfere controle ao entry point do ZK.
7. ZK inicializa estruturas mínimas, memória, exceções e subsistemas em ordem controlada.
8. O kernel inicia os primeiros serviços e, em fases posteriores, o ambiente de usuário.

O fluxo é uma sequência arquitetural planejada, não uma funcionalidade existente.

## 5. Contratos que a Fase 1 deve especificar

- ABI de entrada do kernel e estrutura de boot.
- Layout de memória física e virtual.
- Convenções de chamada entre Assembly e C++.
- Tratamento de exceções e interrupções.
- Interface da HAL.
- Ownership e ciclo de vida de recursos.
- Contratos de alocação e liberação.
- Modelo de threads e sincronização.
- ABI de syscalls.
- Interfaces do VFS, ZDF, ZIPC e ZSF.
- Política de erros e logging.

## 6. Organização dos diretórios

| Diretório | Responsabilidade |
|---|---|
| `boot/` | ZBL e artefatos de inicialização |
| `kernel/` | núcleo e subsistemas do ZK |
| `platforms/x86_64/` | código específico da plataforma inicial |
| `drivers/` | framework e drivers |
| `filesystem/` | VFS, ZenithFS e formatos adicionais |
| `ipc/` | ZIPC |
| `security/` | ZSF |
| `network/` | interfaces e protocolos de rede |
| `power/` | energia e estados de plataforma |
| `graphics/` | renderização e compositor |
| `desktop/` | ambiente de usuário gráfico |
| `ui/` | componentes de interface |
| `services/` | serviços de sistema |
| `applications/` | aplicativos nativos |
| `app_manager/` | instalação e ciclo de vida de aplicativos |
| `runtime/` | suporte de execução em espaço de usuário |
| `libraries/` | bibliotecas compartilhadas |
| `sdk/` | APIs e ferramentas para desenvolvimento |
| `tools/` | ferramentas auxiliares do projeto |
| `tests/` | testes automatizados |
| `benchmarks/` | medições reproduzíveis |
| `configuration/` | configurações de build e execução |
| `docs/` | documentação técnica |
| `packaging/` | imagens, pacotes e instalação |
| `assets/` | recursos visuais e fontes |

A organização poderá ser refinada na Fase 1, mas alterações devem manter uma única responsabilidade clara por diretório.
