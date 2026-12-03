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

## Driver Ethernet E1000 (QEMU)

Foi adicionado um driver inicial para Intel 82540EM (PCI `8086:100E`), usado pelo dispositivo `e1000` do QEMU. O driver localiza o BAR MMIO, habilita memory decoding e bus mastering via PCI, inicializa rings RX/TX com DMA abaixo de 4 GiB, obtém o MAC pela EEPROM e oferece envio/recepção Ethernet por polling. Ele é registrado no boot antes da enumeração PCI. A interface IPv4 estática (`10.0.2.15` no smoke QEMU) integra ARP e ICMPv4: responde a ARP requests para o endereço local e a ICMP echo requests, com validação dos checksums de entrada e construção dos checksums de saída. O loop do Zeus chama o processamento de rede com orçamento limitado por iteração. Ainda não há DHCP, UDP/TCP em runtime, roteamento, sockets, interrupções de rede, filas múltiplas, offloads ou suporte a outros controladores.

## Limites atuais — não anunciar como suporte funcional

- Rede possui driver E1000 com TX/RX DMA por polling, ARP/ICMPv4 em runtime, endpoints UDP e cliente DHCP (Discover/Offer/Request/ACK). O smoke QEMU confirma uma concessão DHCP. Ainda faltam TCP em runtime, roteamento, IPv6, sockets completos, integração com processos, interrupções de rede e testes de tráfego externo/físico.
- Áudio possui driver Intel AC97 (`8086:2415`) para QEMU, com DMA de 32 buffers PCM, BDL, configuração estéreo 16-bit/48 kHz e início de reprodução de tom de teste. O smoke OVMF confirmou a inicialização do controlador e do caminho de playback com backend de áudio `none`; isso não valida som audível nem hardware físico. Ainda faltam interrupções, fila de áudio contínua, mixer/volume, múltiplos formatos no driver e testes em hardware real.
- O controlador xHCI QEMU (`1b36:000d`) é descoberto via PCI; o BAR MMIO de 64 bits é mapeado no espaço virtual supervisor com cache desabilitado, mesmo acima de 4 GiB. O driver executa reset, configura DCBAA, command ring, event ring e ERST, inicia o controlador, faz polling de eventos de conclusão, reseta portas conectadas, habilita slots, executa Address Device e lê o descritor USB padrão por uma transferência de controle no EP0. O smoke OVMF exige e valida a porta conectada, slot habilitado, endereço atribuído e leitura do descritor. Ainda faltam leitura completa de descritores de configuração, Set Configuration, descoberta de endpoints, transferências bulk/interrupt e USB mass storage. EHCI não é suportado.
- ACPI valida RSDP/SDT, interpreta MADT/FADT, executa reset por System I/O e interpreta PM1a/PM1b control blocks. Há API de despacho e execução de S5 por PM1 com `SLP_TYP`/`SLP_EN`, preservando `SCI_EN`; os tipos de sono ainda precisam ser fornecidos pelo chamador (não há parser AML para extrair `_S5`). Reset por System Memory ainda não é suportado porque exige mapeamento MMIO seguro. Gerenciamento térmico e bateria continuam ausentes.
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

1. Validar tráfego ARP/ICMPv4 no QEMU; implementar DHCP e UDP, depois máquina de estados TCP e sockets.
2. Completar o driver AC97 com progresso DMA monitorado, interrupções, fila PCM contínua e validação audível em backend e hardware.
3. Completar enumeração xHCI com Address Device e leitura de descritores; implementar transferências de controle/bulk/interrupt e USB mass storage.
4. Integrar descoberta ACPI/AML de `_S5`, expor reboot/shutdown no sistema e implementar gerenciamento térmico/energia.
5. Inicialização AP INIT/SIPI, TLB shootdown, locks SMP-safe e scheduler por CPU.
6. Testes de integração, falhas de dispositivo, concorrência, estabilidade e compatibilidade.

O teste `ethernet-arp-icmpv4-runtime-test` usa uma NIC simulada para validar respostas ARP e ICMPv4, endereços, checksums e estatísticas da interface. O smoke test OVMF inicializa o driver E1000 e a interface IPv4 durante o boot. O smoke QEMU verifica xHCI até a leitura do descritor USB padrão e verifica AC97 até o início do playback PCM.

O VMM agora expõe mapeamento supervisor MMIO não cacheável para BARs de dispositivos acima de 4 GiB, com teste host-side de mapeamento e remoção.\n\nO build, CTest, boot OVMF e GDB smoke atuais passam com xHCI, AC97, DHCP e self-IPI do Local APIC.\n\nA fase permanece **incompleta** até que os marcos restantes sejam implementados e aprovados.
