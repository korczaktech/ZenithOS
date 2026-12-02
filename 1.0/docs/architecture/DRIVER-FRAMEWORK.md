# Zenith Driver Framework (ZDF)

## Ownership

Barramentos descobrem hardware e publicam descritores; ZDF mantém o catálogo de dispositivos e associa drivers. Drivers não enumeram outros barramentos e não acessam estruturas privadas de outro driver.

## Device descriptor

Cada dispositivo possui ID de kernel, nome, barramento, endereço do barramento, IDs de fabricante/dispositivo, classe PCI, revisão, lista limitada de recursos, estado, driver associado e dados privados do driver. Recursos podem descrever portas I/O, MMIO, IRQ e DMA. A presença de um descritor não significa que o recurso já foi reservado ou mapeado.

## Driver descriptor and matching

Um driver declara nome, barramento, critérios de matching e callbacks probe/remove. IDs 0xFFFF e classes 0xFF representam wildcard. O primeiro driver registrado que casar é sondado. Probe retorna sucesso apenas depois de inicializar o dispositivo. Se falhar, remove é chamado para desfazer estado parcial e o dispositivo permanece Discovered para outra tentativa.

## Lifecycle

Discovered -> Probing -> Bound; probe recusado retorna a Discovered; remoção chama remove e muda para Removed. Falhas permanentes de hardware poderão usar Failed em uma extensão futura. Não há unload dinâmico de módulos.

## Limits

A implementação inicial usa arrays estáticos (256 dispositivos, 32 drivers), callbacks síncronos em Ring 0 e single-core. Não há locking, dependências entre drivers, hot-plug, isolamento, módulo carregável, gestão de energia ou alocação dinâmica de recursos. Antes de habilitar DMA ou MMIO, o kernel deve fornecer APIs de reserva, mapeamento e validação.
