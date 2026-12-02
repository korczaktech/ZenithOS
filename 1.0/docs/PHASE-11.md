# Fase 11 — Drivers e hardware

**Estado:** concluída e validada pela CI no workflow #276 (build, 10 testes CTest, QEMU/OVMF e GDB).

## Objetivo

Entregar a primeira infraestrutura funcional de dispositivos do ZenithOS: Zenith Driver Framework (ZDF), descoberta PCI e driver serial 16550. Esta fase estabelece contratos de recursos e ciclo de vida sem declarar suporte para controladores ainda não implementados.

## Entregáveis

- [x] Modelo comum de dispositivo, barramento, estado e recursos.
- [x] Registro estático de drivers e dispositivos, sem alocação dinâmica.
- [x] Matching por barramento, IDs PCI e classe/subclasse/interface.
- [x] Ciclo de vida Discovered -> Probing -> Bound, falha de probe recuperável e remoção.
- [x] Acesso PCI Configuration Mechanism #1 (CF8/CFC).
- [x] Descoberta de funções PCI, dispositivos multifunção e barramentos secundários.
- [x] Leitura de IDs, classe, command/status e metadados BAR sem reprogramar BARs.
- [x] Driver UART 16550 para COM1, 115200 baud, 8N1, FIFO e I/O polling.
- [x] Registro do COM1 no ZDF e saída serial de diagnóstico.
- [x] Testes host-side para ZDF e enumeração PCI simulada.
- [x] Build, 10 testes CTest, boot QEMU/OVMF e GDB aprovados na CI (workflow #276).

## Limites explícitos

- O ZDF usa tabelas estáticas limitadas a 256 dispositivos e 32 drivers.
- O probe roda em Ring 0 e em contexto síncrono; não há isolamento de drivers.
- O PCI usa mecanismo de configuração legado; ECAM/PCIe avançado, hot-plug, MSI/MSI-X e DMA não são suportados.
- BARs são apenas enumerados; não são dimensionados, reservados nem mapeados.
- UART opera por polling; não há IRQ serial nem buffer assíncrono.
- Não há ainda drivers de armazenamento, USB, rede, áudio, framebuffer ou teclado.
- O teste de hardware executa em QEMU/OVMF; hardware físico ainda precisa de validação separada.

## Critérios de aceitação

1. Build freestanding compila todos os novos componentes com warnings tratados como erros.
2. CTest verifica registro, matching, probe, remoção, falha recuperável e invariantes do ZDF.
3. Teste PCI simulado cobre funções múltiplas, barramento secundário e limite de resultados.
4. Boot QEMU descobre dispositivos PCI e registra COM1 no ZDF.
5. A saída serial contém o marcador de inicialização UART.
6. GDB continua conectando e resolvendo símbolos do kernel.

## Arquitetura

O ZDF não depende de PCI: barramentos descobrem dispositivos e os registram através da API comum. Drivers declaram critérios de matching e callbacks probe/remove. Recursos de hardware são descritos, mas a aquisição real de MMIO, IRQ e DMA será adicionada com os respectivos subsistemas de segurança e memória.

O PCI é enumerado por varredura dos 256 números de barramento e dos 32 slots, respeitando o bit multifunction do header type. O driver UART é um dispositivo de plataforma, não um dispositivo PCI.

## Resultado da validação

- Workflow: [ZenithOS Build #276](https://github.com/korczaktech/ZenithOS/actions/runs/46976653329).
- Build freestanding do kernel e bootloader aprovado.
- CTest: 10/10 testes aprovados, incluindo ZDF e enumeração PCI simulada.
- QEMU/OVMF: boot completo, descoberta PCI, inicialização e saída serial COM1, registro do ZDF e invariantes aprovados pelo smoke test.
- GDB remoto: conexão e resolução dos símbolos do kernel aprovadas.
