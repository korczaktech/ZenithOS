# Fase 18 — Recursos avançados

**Estado:** em desenvolvimento; fundações de protocolos e formatos implementadas, integração com hardware pendente.  
**Plataforma-alvo:** x86_64 / UEFI.  
**Dependências:** fases 6, 10, 11, 13 e 16.

## Entregas desta etapa

- Rede: analisadores sem alocação dinâmica para Ethernet (incluindo VLAN simples), IPv4, IPv6 (com cabeçalhos de extensão limitados), UDP e TCP; parsing e construção de ARP IPv4; parsing de ICMPv4 e geração de resposta echo; validação de checksum UDP/TCP sobre pseudo-cabeçalho IPv4 e IPv6.
- Áudio: buffer circular de PCM com formatos mono/estéreo de 8, 16, 24 e 32 bits, controle de capacidade e estatísticas de underrun/overrun.
- USB: caminhamento seguro de descritores e validação de descritores de configuração, interfaces e endpoints.
- Energia/ACPI: descoberta de RSDP/XSDT/RSDT, parsing de MADT/FADT/DSDT, extração dos tipos S5 pelo AML `_S5_`, comandos Zeus de reboot e shutdown e execução de reset/S5 por registradores ACPI System I/O validados.
- SMP: tabela fixa de CPUs descobertas e máquina de estados para acompanhar descoberta, inicialização, operação, falha e desligamento lógico.
- Build: objetos freestanding integrados ao ELF do kernel e teste host-side adicionado ao CTest.

## Driver Ethernet E1000 (QEMU)

Foi adicionado um driver inicial para Intel 82540EM (PCI `8086:100E`), usado pelo dispositivo `e1000` do QEMU. O driver localiza o BAR MMIO, habilita memory decoding e bus mastering via PCI, inicializa rings RX/TX com DMA abaixo de 4 GiB, obtém o MAC pela EEPROM e oferece envio/recepção Ethernet por polling. Ele é registrado no boot antes da enumeração PCI. A interface E1000 integra ARP, ICMPv4, UDP, DHCP e um caminho TCP inicial: responde a ARP/ICMP Echo, oferece oito bindings UDP, executa DHCP Discover/Offer/Request/ACK e aceita listeners TCP com tabela fixa de conexões, handshake SYN/SYN-ACK/ACK e envio de dados. Um serviço de eco na porta 4242 é validado pelo smoke QEMU através de host forwarding. O loop do Zeus processa RX com orçamento limitado. Ainda faltam retransmissão, reordenação, controle de congestionamento/janela, sockets completos, roteamento, IPv6, integração com processos, interrupções de rede, filas múltiplas, offloads e outros controladores.

## Limites atuais — não anunciar como suporte funcional

- Rede possui driver E1000 com TX/RX DMA por polling, ARP/ICMPv4, UDP, DHCP e TCP inicial em runtime. TCP inclui checksum, handshake, listeners fixos, envio/recepção de dados, uma transmissão de dados em voo por conexão, retransmissão limitada em intervalos fixos e timeout de cinco tentativas para SYN-ACK e payload não confirmado. O teste host-side simula perda de ACK, verifica retransmissões, timeout e cancelamento após ACK; o smoke QEMU verifica echo TCP via host forwarding. Foi adicionado parsing IPv6 sem alocação dinâmica, com validação do cabeçalho base, limite de oito cabeçalhos de extensão e rejeição explícita de fragmentos que exigem reassembly. O caminho Ethernet/E1000 agora despacha IPv6, oferece configuração de endereço, atribui endereço link-local EUI-64 durante a inicialização, envia e recebe UDPv6 com checksum obrigatório, responde a ICMPv6 Echo e Neighbor Solicitation (incluindo DAD), valida Neighbor Advertisement e mantém cache fixo de 16 vizinhos com consulta explícita. A resolução automática de MAC para destinos remotos, expiração/estado NUD do cache, TCPv6 e roteamento continuam ausentes. Ainda faltam controle de congestionamento adaptativo, janelas deslizantes com múltiplos segmentos, reordenação, retransmissão seletiva, roteamento, Neighbor Discovery, UDP/TCP sobre IPv6, API de sockets integrada a processos, interrupções de rede e testes externos/físicos.
- Áudio possui driver Intel AC97 (`8086:2415`) para QEMU, com DMA de 32 buffers PCM, BDL, configuração estéreo 16-bit/48 kHz e início de reprodução de tom de teste. O smoke OVMF confirma inicialização e avanço do índice de descritor DMA no backend de áudio `none`; isso não valida som audível nem hardware físico. O driver expõe polling de progresso, erros FIFO e parada/underrun. Ainda faltam interrupções, fila de áudio contínua, mixer/volume, múltiplos formatos no driver e testes em hardware real.
- O controlador xHCI QEMU (`1b36:000d`) é descoberto via PCI; o BAR MMIO de 64 bits é mapeado no espaço virtual supervisor com cache desabilitado, mesmo acima de 4 GiB. O driver executa reset, configura DCBAA, command ring, event ring e ERST, inicia o controlador, faz polling de eventos de conclusão, reseta portas conectadas, habilita slots, executa Address Device e lê descritores de dispositivo/configuração no EP0. Para interfaces USB Mass Storage Bulk-Only Transport, descobre endpoints bulk, executa Configure Endpoint e Set Configuration, envia CBW, processa CSW e executa SCSI INQUIRY, READ CAPACITY(10), READ(10) e WRITE(10). O controlador publica o dispositivo como `storage::BlockDevice`, com leitura e escrita de até 32 setores por chamada e SYNCHRONIZE CACHE para flush. O smoke OVMF lê o setor zero através da API de bloco e executa flush. Uma execução QEMU controlada também validou WRITE(10), readback, restauração e flush; esse teste de escrita foi removido do boot automático para não modificar mídia USB física sem autorização. Transferências bulk genéricas fora do fluxo BOT, reset recovery BOT, múltiplos LUNs, hotplug robusto, interrupções USB e EHCI ainda não são suportados.
- ACPI descobre RSDP e XSDT/RSDT a partir do BootInfo, valida SDTs, interpreta MADT/FADT, inicializa a topologia BSP/AP descoberta e lê a DSDT para extrair os tipos de sono `_S5_` pelo AML. O Zeus expõe `reboot` (registrador ACPI Reset) e `shutdown` (S5 por PM1a/PM1b com `SLP_TYP`/`SLP_EN`, preservando `SCI_EN`), com acesso System I/O ou System Memory mapeado como MMIO supervisor não cacheável. O smoke QEMU valida o pedido S5 e o desligamento da VM. Reset por System Memory agora usa uma janela MMIO supervisor não cacheável, com validação de largura/alinhamento, mapeamento temporário e limpeza da janela após a escrita; o caminho QEMU usado no smoke continua sendo System I/O. Gerenciamento térmico e bateria continuam ausentes.
- O BSP inicializa xAPIC, valida self-IPI e usa timer periódico calibrado a 100 Hz. O boot mapeia uma página de RAM baixa executável para o trampoline SIPI, envia INIT/SIPI aos APs habilitados, prepara CR0/CR4/EFER e estado x87/SSE, configura Local APIC e IDT em cada AP e valida entrega de IPI remoto. O smoke OVMF com `-smp 2` exige AP online e resposta ao IPI. Os APs iniciados permanecem em idle; o VMM invalida TLBs remotas por IPI síncrono e aguarda confirmação de cada AP. O scheduler atual agora serializa criação, consulta e troca de contexto com spinlock IRQ-safe, e os drivers E1000, xHCI e AC97 serializam o acesso às respectivas filas/rings e ao estado compartilhado. A tabela de topologia SMP também protege mutações e snapshots com lock atômico e rejeita reinicialização destrutiva. Isso evita corridas nas estruturas protegidas, mas não equivale a escalonamento multicore: o scheduler ainda mantém um único índice/contexto global. Ainda faltam filas e estado de execução por CPU, inicialização do scheduler nos APs, timer/contabilidade por CPU, migração/preempção multicore e testes reais de concorrência entre CPUs. O PIC/PIT deixa de ser a fonte do tick do BSP após a calibração.
- Nenhum suporte físico é declarado com base apenas nos parsers e estruturas desta etapa.

## Testes

O teste `phase18-advanced-resource-foundations` verifica:
- parsing Ethernet/IPv4/IPv6/UDP, limites e checksum IPv4;
- parsing IPv6 com cabeçalho Hop-by-Hop, limite de cabeçalhos de extensão e rejeição de fragmentos que exigem reassembly; checksums UDPv6/TCPv6 com pseudo-cabeçalho;
- construção/parsing ARP IPv4, validação de formato e endereços;
- parsing de ICMPv4, geração de echo reply e checksum;
- parsing de cabeçalho TCP, validação do data offset e checksum TCP com pseudo-cabeçalho IPv4;
- validação do checksum UDP com pseudo-cabeçalho IPv4;
- escrita/leitura PCM, preservação da ordem e underrun;
- validação de descritores USB e rejeição de contagem inconsistente;
- checksums RSDP/FADT/DSDT, parsing de entradas MADT de CPU/IOAPIC, extração AML de `_S5_`, validação/despacho do reset register, rejeição segura de reset MMIO não mapeado e rejeição segura de PM1 System Memory quando o mapeamento não está disponível;
- invariantes e transições permitidas da topologia SMP.

A conclusão da Fase 18 exige, além desses testes, drivers e caminhos de hardware funcionais, integração de rede/áudio/USB/ACPI/SMP no boot, testes QEMU com dispositivos emulados e validação em hardware para cada classe declarada suportada.

## Próximos marcos obrigatórios

1. Completar TCP com congestionamento adaptativo, janela deslizante, reordenação e retransmissão seletiva; completar IPv6 com resolução automática de MAC, expiração/estado NUD do cache, TCPv6 e roteamento; integrar sockets aos processos e executar testes de tráfego externos.
2. Completar o driver AC97 com progresso DMA monitorado, interrupções, fila PCM contínua e validação audível em backend e hardware.
3. Completar USB Mass Storage com BOT reset recovery, múltiplos LUNs, ring recycling e hotplug; implementar interrupções USB e avaliar EHCI.
4. Completar gerenciamento térmico/energia e bateria; adicionar testes de escrita real em registradores GAS System Memory e validar em hardware compatível.
5. Integrar scheduler por CPU e locks SMP-safe; adicionar testes de concorrência, falhas de AP e estabilidade.

O teste `ethernet-arp-icmpv4-runtime-test` usa uma NIC simulada para validar respostas ARP e ICMPv4, endereços, checksums e estatísticas da interface. O smoke test OVMF inicializa o driver E1000 e a interface IPv4 durante o boot. O smoke QEMU verifica xHCI com USB Mass Storage BOT, publicação de `BlockDevice`, leitura do setor de boot, flush e wrap dos rings de transferência/eventos, DHCP, echo TCP por host forwarding, AC97, timer periódico Local APIC e shutdown ACPI S5. O teste de checksum TCP também passou no CTest. Uma execução de teste separada no QEMU também passou por WRITE(10), readback e restauração.

O VMM expõe uma janela supervisor MMIO não cacheável, compartilhada entre espaços de endereço, para BARs acima de 4 GiB. Há testes host-side de mapeamento, herança e remoção. O build, CTest, boot OVMF e GDB smoke passaram com xHCI Mass Storage até leitura/flush via `BlockDevice`, AC97, DHCP e Local APIC com timer periódico. Validação automatizada com AP INIT/SIPI e IPI remoto: [GitHub Actions #47032939572](https://github.com/korczaktech/ZenithOS/actions/runs/47032939572) concluída com sucesso. O pipeline passou pela compilação, CTest, validação dos binários, smoke OVMF e teste GDB. O smoke executou TCP echo via host forwarding, leitura do bloco USB, fila PCM AC97 com lote DMA iniciado, wrap dos rings xHCI, DHCP, timer Local APIC, descoberta MADT com dois vCPUs, inicialização AP INIT/SIPI, IPI remoto e TLB shootdown, reboot ACPI seguido de um segundo boot e desligamento ACPI S5. Isso valida QEMU/OVMF, não substitui testes em hardware físico.

A fase permanece **incompleta** até que os marcos restantes sejam implementados e aprovados.
