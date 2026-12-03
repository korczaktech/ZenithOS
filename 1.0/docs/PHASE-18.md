# Fase 18 — Recursos avançados

**Estado:** em desenvolvimento; fundações de protocolos e formatos implementadas, integração com hardware pendente.  
**Plataforma-alvo:** x86_64 / UEFI.  
**Dependências:** fases 6, 10, 11, 13 e 16.

## Entregas desta etapa

- Rede: analisadores sem alocação dinâmica para Ethernet (incluindo VLAN simples), IPv4, UDP e TCP; parsing e construção de ARP IPv4; parsing de ICMPv4 e geração de resposta echo; validação de checksum UDP sobre pseudo-cabeçalho IPv4.
- Áudio: buffer circular de PCM com formatos mono/estéreo de 8, 16, 24 e 32 bits, controle de capacidade e estatísticas de underrun/overrun.
- USB: caminhamento seguro de descritores e validação de descritores de configuração, interfaces e endpoints.
- Energia/ACPI: validação de RSDP e tabelas SDT, parsing da MADT e da FADT, validação do reset register, despacho por callback e execução de reset x86 por registrador ACPI System I/O validado (MMIO não mapeado é rejeitado).
- SMP: tabela fixa de CPUs descobertas e máquina de estados para acompanhar descoberta, inicialização, operação, falha e desligamento lógico.
- Build: objetos freestanding integrados ao ELF do kernel e teste host-side adicionado ao CTest.

## Driver Ethernet E1000 (QEMU)\n\nFoi adicionado um driver inicial para Intel 82540EM (PCI `8086:100E`), usado pelo dispositivo `e1000` do QEMU. O driver localiza o BAR MMIO, habilita memory decoding e bus mastering via PCI, inicializa rings RX/TX com DMA abaixo de 4 GiB, obtém o MAC pela EEPROM e oferece envio/recepção Ethernet por polling. Ele é registrado no boot antes da enumeração PCI. A interface ainda não está conectada ao stack IPv4/UDP/ICMP nem possui interrupções de rede, filas múltiplas, offloads ou suporte a outros controladores.\n\n## Limites atuais — não anunciar como suporte funcional

- Rede possui um driver E1000 inicial com TX/RX DMA por polling, mas ainda não possui integração do driver com o stack de protocolos, resolução ARP em runtime, roteamento, IPv6, controle ICMP completo, máquina de estados TCP, sockets ou integração com processos. O driver ainda precisa de testes de tráfego automatizados no QEMU e validação física.
- Áudio ainda não possui driver de controlador, mixer, temporização por hardware ou reprodução física.
- USB ainda não possui controlador xHCI/EHCI, enumeração no barramento, transferências, interrupções ou USB mass storage.
- ACPI possui execução do reset register em System I/O; reset por System Memory ainda não é suportado porque exige mapeamento MMIO seguro. Sleep/shutdown, gerenciamento térmico e bateria continuam ausentes.
- SMP ainda não inicia APs por INIT/SIPI, não configura Local APIC por CPU e não possui scheduler multicore nem primitivas de sincronização SMP-safe.
- Nenhum suporte físico é declarado com base apenas nos parsers e estruturas desta etapa.

## Testes

O teste `phase18-advanced-resource-foundations` verifica:
- parsing Ethernet/IPv4/UDP, limites e checksum IPv4;
- construção/parsing ARP IPv4, validação de formato e endereços;
- parsing de ICMPv4, geração de echo reply e checksum;
- parsing de cabeçalho TCP e validação do data offset;
- validação do checksum UDP com pseudo-cabeçalho IPv4;
- escrita/leitura PCM, preservação da ordem e underrun;
- validação de descritores USB e rejeição de contagem inconsistente;
- checksums RSDP/FADT, parsing de entradas MADT de CPU/IOAPIC, validação/despacho do reset register e rejeição segura de reset MMIO não mapeado;
- invariantes e transições permitidas da topologia SMP.

A conclusão da Fase 18 exige, além desses testes, drivers e caminhos de hardware funcionais, integração de rede/áudio/USB/ACPI/SMP no boot, testes QEMU com dispositivos emulados e validação em hardware para cada classe declarada suportada.

## Próximos marcos obrigatórios

1. Integrar o E1000 ao stack ARP/IPv4/ICMP/UDP, adicionar testes de tráfego QEMU; depois máquina de estados TCP e sockets.
2. Driver de áudio emulado, buffers DMA e reprodução PCM verificável.
3. Controlador xHCI, enumeração e transferências de controle/bulk/interrupt.
4. ACPI MADT/FADT, Local APIC, temporizadores e operações seguras de reboot/shutdown.
5. Inicialização AP INIT/SIPI, TLB shootdown, locks SMP-safe e scheduler por CPU.
6. Testes de integração, falhas de dispositivo, concorrência, estabilidade e compatibilidade.

A fase permanece **incompleta** até que esses marcos sejam implementados e aprovados.
