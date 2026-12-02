# Barramento PCI x86_64

A primeira implementação usa PCI Configuration Mechanism #1 (portas CF8/CFC). A enumeração percorre todos os 256 números de barramento e 32 slots, consultando funções adicionais somente quando o bit multifunction do header type está definido.

O scanner lê vendor/device IDs, revisão, programming interface, subclass, class, command/status, header type e metadados dos BARs. BARs de I/O, MMIO, prefetchable e 64-bit são identificados. BARs não são dimensionados por escrita de all-ones, não são reservados e não são mapeados.

Limites: sem PCIe ECAM, hot-plug, MSI/MSI-X, interrupções PCI, DMA, IOMMU, bridges com janelas de recursos ou drivers específicos de armazenamento/rede. A varredura dos números de barramento permite encontrar funções nos buses secundários quando o firmware já os enumerou.
