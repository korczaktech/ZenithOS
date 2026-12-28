#!/usr/bin/env bash
set -euo pipefail
BUILD_DIR="${1:-build}"
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT_DIR"
for tool in qemu-system-x86_64 mkfs.fat mmd mcopy timeout python3; do command -v "$tool" >/dev/null 2>&1 || { echo "Ferramenta ausente: $tool" >&2; exit 1; }; done
[[ -f "$BUILD_DIR/BOOTX64.EFI" && -f "$BUILD_DIR/zenith.elf" ]] || { echo "Compile ZBL/kernel primeiro." >&2; exit 1; }
OVMF_CODE="${OVMF_CODE:-}"; OVMF_VARS="${OVMF_VARS:-}"
if [[ -z "$OVMF_CODE" ]]; then for p in /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/OVMF/OVMF_CODE.fd /usr/share/edk2/ovmf/OVMF_CODE.fd; do [[ -f "$p" ]] && OVMF_CODE="$p" && break; done; fi
if [[ -z "$OVMF_VARS" ]]; then for p in /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/OVMF/OVMF_VARS.fd /usr/share/edk2/ovmf/OVMF_VARS.fd; do [[ -f "$p" ]] && OVMF_VARS="$p" && break; done; fi
[[ -f "$OVMF_CODE" && -f "$OVMF_VARS" ]] || { echo "OVMF ausente" >&2; exit 1; }
bash scripts/create-esp.sh "$BUILD_DIR"; cp "$OVMF_VARS" "$BUILD_DIR/OVMF_VARS.fd"
SERIAL="$BUILD_DIR/uefi-smoke.log"; DEBUG="$BUILD_DIR/kernel-debug.log"; TCP_RESULT="$BUILD_DIR/tcp-test-result.log"; MONITOR="$BUILD_DIR/qemu-monitor.sock"; rm -f "$SERIAL" "$DEBUG" "$TCP_RESULT" "$MONITOR"
send_command() {
  local command="$1"
  local i
  # UART RX FIFO is finite; pace characters to avoid overruns.
  for ((i=0; i<${#command}; ++i)); do
    printf '%s' "${command:i:1}"
    sleep 0.03
  done
  printf '\r'
  sleep 0.2
}
capture_screenshot() {
  local output="$1"
  python3 - "$MONITOR" "$output" <<'PY'
import os, socket, sys, time
monitor = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
monitor.settimeout(2.0)
for _ in range(100):
    try:
        monitor.connect(sys.argv[1])
        break
    except OSError:
        time.sleep(0.1)
else:
    raise SystemExit("QEMU monitor socket did not become available")
try:
    monitor.recv(4096)
except OSError:
    pass
monitor.sendall(("screendump " + sys.argv[2] + "\n").encode())
time.sleep(0.6)
try:
    monitor.recv(4096)
except OSError:
    pass
monitor.close()
if not os.path.isfile(sys.argv[2]) or os.path.getsize(sys.argv[2]) < 1024:
    raise SystemExit("QEMU did not produce screenshot: " + sys.argv[2])
PY
}
wait_for_marker() {
  local marker="$1"
  local attempts="$2"
  for ((attempt=0; attempt<attempts; ++attempt)); do
    grep -q "$marker" "$DEBUG" 2>/dev/null && return 0
    sleep 0.1
  done
  echo "Marker ausente durante o boot: $marker" >&2
  cat "$DEBUG" >&2 || true
  return 1
}
set +e
{
  wait_for_marker ZENITH_SPLASH_VISIBLE 150 || exit 1
  capture_screenshot "$PWD/$BUILD_DIR/splash.ppm" || exit 1

  wait_for_marker ZENITH_LOGIN_SCREEN_READY 600 || exit 1
  capture_screenshot "$PWD/$BUILD_DIR/login.ppm" || exit 1

  # Wait for networking and the Zeus prompt before the remaining smoke tests.
  for attempt in $(seq 1 12); do
    if grep -q ZENITH_TCP_LISTENER_READY "$DEBUG" && grep -q ZENITH_DHCP_BOUND "$DEBUG"; then break; fi
    sleep 1
  done
  tcp_response_hex="$(timeout 4 bash -c 'exec 3<>/dev/tcp/127.0.0.1/44242; printf "ZENITH_TCP_ECHO_TEST" >&3; timeout 2 dd bs=1 count=20 status=none <&3 | od -An -tx1 | tr -d " \\n"' 2>/dev/null || true)"
  if [[ "$tcp_response_hex" == "5a454e4954485f5443505f4543484f5f54455354" ]]; then
    printf 'PASS\n' > "$TCP_RESULT"
  else
    printf 'TCP echo host test failed, response hex: %s\n' "$tcp_response_hex" >&2
  fi
  send_command 'usbtest'
  for attempt in $(seq 1 15); do
    grep -q ZENITH_USB_RING_WRAP_PASS "$DEBUG" && break
    sleep 1
  done
  send_command 'reboot'
  for attempt in $(seq 1 20); do
    listener_count="$(grep -o ZENITH_TCP_LISTENER_READY "$DEBUG" | wc -l)"
    dhcp_count="$(grep -o ZENITH_DHCP_BOUND "$DEBUG" | wc -l)"
    if [[ "$listener_count" -ge 2 && "$dhcp_count" -ge 2 ]]; then break; fi
    sleep 1
  done
  send_command 'help'
  send_command 'uname'
  send_command 'version'
  send_command 'uptime'
  send_command 'session'
  send_command 'echo zenith-shell-smoke-pass'
  send_command 'logout'
  send_command 'session'
  send_command 'status'
  send_command 'clear'
  send_command 'shutdown'
} | timeout 90s qemu-system-x86_64 -machine q35 -m 256M -smp 2 -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" -drive if=pflash,format=raw,file="$BUILD_DIR/OVMF_VARS.fd" -drive if=none,id=esp,format=raw,file="$BUILD_DIR/zenith-esp.img" -device qemu-xhci -device usb-storage,drive=esp -netdev user,id=net0,hostfwd=tcp::44242-:4242 -device e1000,netdev=net0 -audiodev none,id=audio0 -device AC97,audiodev=audio0 -serial stdio -debugcon "file:$DEBUG" -global isa-debugcon.iobase=0xe9 -display vnc=127.0.0.1:0 -monitor "unix:$MONITOR,server,nowait" > "$SERIAL"
QEMU_STATUS=${PIPESTATUS[1]}
set -e
python3 - "$BUILD_DIR/splash.ppm" "$BUILD_DIR/login.ppm" <<'PY'
import hashlib, pathlib, sys
from collections import Counter
def inspect(path):
    raw = pathlib.Path(path).read_bytes()
    pos = 0
    values = []
    while len(values) < 4:
        while pos < len(raw) and raw[pos] in b" \t\r\n":
            pos += 1
        if pos < len(raw) and raw[pos] == 35:
            while pos < len(raw) and raw[pos] not in b"\r\n":
                pos += 1
            continue
        start = pos
        while pos < len(raw) and raw[pos] not in b" \t\r\n":
            pos += 1
        values.append(raw[start:pos].decode("ascii"))
    magic, width, height, maximum = values
    if magic != "P6" or maximum != "255":
        raise SystemExit(f"Formato PPM invalido: {path}")
    if pos < len(raw) and raw[pos] == 13:
        pos += 1
        if pos < len(raw) and raw[pos] == 10:
            pos += 1
    elif pos < len(raw):
        pos += 1
    pixels = raw[pos:]
    if len(pixels) != int(width) * int(height) * 3:
        raise SystemExit(f"Dimensoes PPM inconsistentes: {path}")
    background = tuple(pixels[:3])
    counts = Counter(tuple(pixels[index:index+3]) for index in range(0, len(pixels), 3))
    unique = set(counts)
    changed = sum(count for color, count in counts.items() if color != background)
    if len(unique) < 3 or changed < 100:
        raise SystemExit(f"Tela sem conteudo grafico suficiente: {path}")
    if path.endswith("splash.ppm"):
        required = {(8, 18, 32): 500000, (87, 214, 255): 1000, (37, 53, 66): 100}
    else:
        required = {
            (11, 16, 32): 100000,
            (23, 36, 58): 10000,
            (47, 128, 237): 1000,
            (255, 255, 255): 100,
        }
    for color, minimum in required.items():
        if counts[color] < minimum:
            raise SystemExit(f"Cor ou elemento esperado ausente em {path}: {color}={counts[color]}")
    print(f"SCREENSHOT_OK {path} {width}x{height} cores={len(unique)} pixels_nao_fundo={changed}")
    return hashlib.sha256(raw).hexdigest()
splash = inspect(sys.argv[1])
login = inspect(sys.argv[2])
if splash == login:
    raise SystemExit("Splash e login produziram a mesma imagem")
PY
grep -q ZENITH_SPLASH_VISIBLE "$DEBUG" || { echo "Tela de inicializacao UEFI nao foi exibida:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_LOGIN_SCREEN_READY "$DEBUG" || { echo "Tela de login NML nao foi exibida:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_ZBL_HANDOFF "$DEBUG" || { echo "ZBL não alcançou handoff:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_KERNEL_ENTRY_READY "$DEBUG" || { echo "Kernel não alcançou kernel_main:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_BOOTINFO_PASS "$DEBUG" || { echo "Kernel não validou o ZenithBootInfo:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_CPU_STATE_PASS "$DEBUG" || { echo "Estado inicial da CPU inválido:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_BSS_PASS "$DEBUG" || { echo "Kernel não inicializou a BSS:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_DATA_PASS "$DEBUG" || { echo "Kernel não inicializou os dados:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_CXX_RUNTIME_PASS "$DEBUG" || { echo "Runtime C++ não foi inicializado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_ABI_PASS "$DEBUG" || { echo "Kernel não passou no teste ABI:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_PMM_READY "$DEBUG" || { echo "PMM não foi inicializado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_PMM_SELF_TEST_PASS "$DEBUG" || { echo "Autoteste do PMM falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_VMM_READY "$DEBUG" || { echo "VMM não foi inicializado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_VMM_SELF_TEST_PASS "$DEBUG" || { echo "Autoteste do VMM falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_ACPI_FADT_PASS "$DEBUG" || { echo "ACPI FADT não foi descoberto:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_ACPI_MADT_PASS "$DEBUG" || { echo "ACPI MADT não foi descoberto:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_SMP_TOPOLOGY_PASS "$DEBUG" || { echo "Topologia SMP não foi inicializada:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_HEAP_READY "$DEBUG" || { echo "Heap não foi inicializado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_HEAP_SELF_TEST_PASS "$DEBUG" || { echo "Autoteste do heap falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_IDT_PIC_PIT_READY "$DEBUG" || { echo "IDT/PIC/PIT não foram inicializados:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_INTERRUPT_TEST_PASS "$DEBUG" || { echo "Autoteste de interrupções falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_LOCAL_APIC_READY "$DEBUG" || { echo "Local APIC não inicializou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_LOCAL_APIC_IPI_TEST_PASS "$DEBUG" || { echo "Autoteste de IPI do Local APIC falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_LOCAL_APIC_TIMER_READY "$DEBUG" || { echo "Timer periódico do Local APIC não inicializou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_SCHEDULER_READY "$DEBUG" || { echo "Scheduler não foi inicializado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_SCHEDULER_SELF_TEST_PASS "$DEBUG" || { echo "Autoteste do scheduler falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_UART_READY "$DEBUG" || { echo "UART 16550 não foi inicializada:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_ZDF_READY "$DEBUG" || { echo "ZDF não foi inicializado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_E1000_READY "$DEBUG" || { echo "Driver E1000 não inicializou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_AC97_READY "$DEBUG" || { echo "Driver AC97 não inicializou a reprodução PCM:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_AC97_PCM_BATCH_STARTED "$DEBUG" || { echo "AC97 não iniciou reprodução dos quadros PCM enfileirados:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_AC97_PCM_QUEUE_READY "$DEBUG" || { echo "AC97 PCM queue não aceitou amostras:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_AC97_DMA_PROGRESS "$DEBUG" || { echo "AC97 não avançou no anel DMA:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_XHCI_READY "$DEBUG" || { echo "Controlador xHCI não inicializou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q XHCI_USB_PORT_CONNECTED "$DEBUG" || { echo "xHCI não detectou uma porta USB conectada:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q XHCI_USB_SLOT_ENABLED "$DEBUG" || { echo "xHCI não conseguiu habilitar um slot USB:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q XHCI_USB_DEVICE_ADDRESSED "$DEBUG" || { echo "xHCI não conseguiu endereçar o dispositivo USB:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q XHCI_USB_DEVICE_DESCRIPTOR_READ "$DEBUG" || { echo "xHCI não conseguiu ler o descritor USB:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q XHCI_USB_CONFIGURATION_READ "$DEBUG" || { echo "xHCI não conseguiu ler o descritor de configuração USB:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q XHCI_USB_MASS_STORAGE_ENDPOINTS "$DEBUG" || { echo "xHCI não identificou endpoints bulk do dispositivo de armazenamento:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q XHCI_USB_MASS_STORAGE_CONFIGURED "$DEBUG" || { echo "xHCI não configurou o dispositivo de armazenamento USB:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -Eq 'XHCI_USB_MASS_STORAGE_(READY|LUN_READY)' "$DEBUG" || { echo "xHCI não concluiu SCSI Inquiry/Read Capacity no armazenamento USB:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q XHCI_USB_MASS_STORAGE_READ10_OK "$DEBUG" || { echo "xHCI não conseguiu ler o primeiro setor via SCSI READ(10):" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_USB_BLOCK_DEVICE_READY "$DEBUG" || { echo "dispositivo de bloco USB não foi publicado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_USB_BLOCK_READ_PASS "$DEBUG" || { echo "leitura de setor pela API de bloco falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_USB_RING_WRAP_PASS "$DEBUG" || { echo "xHCI transfer/event ring wraparound failed:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_USB_BLOCK_FLUSH_PASS "$DEBUG" || { echo "flush do dispositivo de bloco USB falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_NETWORK_INTERFACE_READY "$DEBUG" || { echo "Interface ARP/ICMPv4 não inicializou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q "^PASS$" "$TCP_RESULT" || { echo "TCP echo test through QEMU host forwarding failed:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_DHCP_BOUND "$DEBUG" || { echo "Cliente DHCP não recebeu uma concessão:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_PCI_ENUMERATION_PASS "$DEBUG" || { echo "Enumeração PCI falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_DRIVER_FRAMEWORK_PASS "$DEBUG" || { echo "Invariantes do ZDF falharam:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_IO_READY "$DEBUG" || { echo "Subsistema de I/O não foi inicializado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_IO_SELF_TEST_PASS "$DEBUG" || { echo "Autoteste de I/O falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_SECURITY_READY "$DEBUG" || { echo "Subsistema de segurança não foi inicializado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_SECURITY_SELF_TEST_PASS "$DEBUG" || { echo "Autoteste de segurança falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_SYSCALL_READY "$DEBUG" || { echo "ABI de syscalls não foi inicializada:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_SYSCALL_SELF_TEST_PASS "$DEBUG" || { echo "Autoteste de syscalls falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_USERMODE_READY "$DEBUG" || { echo "Ambiente Ring 3 não foi preparado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_USERMODE_SELF_TEST_PASS "$DEBUG" || { echo "Execução/isolamento de processos de usuário falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_FRAMEBUFFER_READY "$DEBUG" || { echo "Framebuffer GOP não foi inicializado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_NML_DEMO_OK "$DEBUG" || { echo "Aplicacao NML nao apresentou a tela de login:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_VFS_READY "$DEBUG" || { echo "VFS não foi inicializado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_ZENITHFS_SELF_TEST_PASS "$DEBUG" || { echo "Autoteste do ZenithFS falhou:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_SHELL_READY "$DEBUG" || { echo "Shell Zeus não foi inicializado:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q "help clear uname version uptime session logout echo status usbtest reboot shutdown exit" "$SERIAL" || { echo "Comando help do Zeus falhou:" >&2; cat "$SERIAL" >&2 || true; exit 1; }
grep -q "ZenithOS 1.0 x86_64 UEFI" "$SERIAL" || { echo "Comando uname do Zeus falhou:" >&2; cat "$SERIAL" >&2 || true; exit 1; }
grep -q "syscall ABI 1.1" "$SERIAL" || { echo "Comando version do Zeus falhou:" >&2; cat "$SERIAL" >&2 || true; exit 1; }
grep -q "PIT ticks:" "$SERIAL" || { echo "Comando uptime do Zeus falhou:" >&2; cat "$SERIAL" >&2 || true; exit 1; }
grep -q "Sessao ativa: 1" "$SERIAL" || { echo "Consulta de sessão inicial falhou:" >&2; cat "$SERIAL" >&2 || true; exit 1; }
grep -q "zenith-shell-smoke-pass" "$SERIAL" || { echo "Comando echo do Zeus falhou:" >&2; cat "$SERIAL" >&2 || true; exit 1; }
grep -q "Nova sessao local iniciada" "$SERIAL" || { echo "Comando logout do Zeus falhou:" >&2; cat "$SERIAL" >&2 || true; exit 1; }
grep -q "Sessao ativa: 2" "$SERIAL" || { echo "Nova sessão não foi criada:" >&2; cat "$SERIAL" >&2 || true; exit 1; }
grep -q "Kernel: online" "$SERIAL" || { echo "Comando status do Zeus falhou:" >&2; cat "$SERIAL" >&2 || true; exit 1; }
grep -q "Solicitando desligamento ACPI S5" "$SERIAL" || { echo "Comando shutdown do Zeus não foi executado:" >&2; cat "$SERIAL" >&2 || true; exit 1; }
grep -q ZENITH_SMP_MULTICORE_DISCOVERED "$DEBUG" || { echo "ACPI MADT não descobriu dois CPUs no QEMU -smp 2:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_SMP_AP_STARTUP_PASS "$DEBUG" || { echo "AP secundário não iniciou via INIT/SIPI:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_SMP_AP_REMOTE_IPI_PASS "$DEBUG" || { echo "AP secundário não respondeu ao IPI remoto:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_SMP_TLB_SHOOTDOWN_PASS "$DEBUG" || { echo "AP não confirmou TLB shootdown remoto:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_ACPI_S5_READY "$DEBUG" || { echo "Parser AML _S5_ não encontrou os tipos de sono:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_SHUTDOWN_REQUESTED "$DEBUG" || { echo "Kernel não enviou solicitação ACPI S5:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q ZENITH_REBOOT_REQUESTED "$DEBUG" || { echo "Kernel não emitiu pedido de reboot ACPI:" >&2; cat "$DEBUG" >&2 || true; exit 1; }
grep -q "Solicitando reinicializacao ACPI" "$SERIAL" || { echo "Comando reboot do Zeus não foi executado:" >&2; cat "$SERIAL" >&2 || true; exit 1; }
if [[ "$QEMU_STATUS" -eq 124 ]]; then echo "QEMU não desligou após ACPI S5." >&2; cat "$DEBUG" >&2 || true; exit 1; fi
grep -q ZENITH_UART_16550_READY "$SERIAL" || { echo "Saída serial COM1 ausente:" >&2; cat "$SERIAL" >&2 || true; exit 1; }
echo "PASS: ZBL -> ExitBootServices -> kernel_main (QEMU exit=$QEMU_STATUS)"
