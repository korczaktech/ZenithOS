cmake_minimum_required(VERSION 3.25)
project(ZenithOSDevelopmentEnvironment LANGUAGES NONE)
find_program(CLANGXX NAMES clang++ REQUIRED)
find_program(LLD NAMES ld.lld REQUIRED)
find_program(LLD_LINK NAMES lld-link REQUIRED)
find_program(NASM NAMES nasm REQUIRED)
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
set(OUT_DIR "${CMAKE_BINARY_DIR}")
set(KERNEL_CPP "${OUT_DIR}/kernel.o")
set(KERNEL_RUNTIME "${OUT_DIR}/runtime-memory.o")
set(KERNEL_INTERRUPTS "${OUT_DIR}/interrupts.o")
set(KERNEL_INTERRUPTS_ASM "${OUT_DIR}/interrupts-stubs.o")
set(KERNEL_PMM "${OUT_DIR}/physical-memory.o")
set(KERNEL_VMM "${OUT_DIR}/virtual-memory.o")
set(KERNEL_HEAP "${OUT_DIR}/kernel-heap.o")
set(KERNEL_SCHEDULER "${OUT_DIR}/kernel-scheduler.o")
set(KERNEL_ZDF "${OUT_DIR}/kernel-zdf.o")
set(KERNEL_PCI "${OUT_DIR}/kernel-pci.o")
set(KERNEL_APIC "${OUT_DIR}/kernel-apic.o")
set(KERNEL_UART "${OUT_DIR}/kernel-uart16550.o")
set(KERNEL_VFS "${OUT_DIR}/kernel-vfs.o")
set(KERNEL_ZENITHFS "${OUT_DIR}/kernel-zenithfs.o")
set(KERNEL_IO "${OUT_DIR}/kernel-io.o")
set(KERNEL_SECURITY "${OUT_DIR}/kernel-security.o")
set(KERNEL_SYSCALL "${OUT_DIR}/kernel-syscall.o")
set(KERNEL_GRAPHICS "${OUT_DIR}/kernel-graphics-framebuffer.o")
set(KERNEL_INPUT "${OUT_DIR}/kernel-input-events.o")
set(INPUT_TEST "${OUT_DIR}/input-events-tests.bin")
set(GRAPHICS_TEST "${OUT_DIR}/graphics-tests.bin")
set(KERNEL_PROCESS "${OUT_DIR}/kernel-process.o")
set(KERNEL_PROCESS_ELF "${OUT_DIR}/kernel-process-elf.o")
set(PROCESS_ELF_TEST "${OUT_DIR}/process-elf-tests.bin")
set(KERNEL_NETWORK "${OUT_DIR}/kernel-network.o")
set(KERNEL_NETWORK_STACK "${OUT_DIR}/kernel-network-stack.o")
set(KERNEL_E1000 "${OUT_DIR}/kernel-e1000.o")
set(KERNEL_NET_INTERFACE "${OUT_DIR}/kernel-network-interface.o")
set(KERNEL_DHCPV6 "${OUT_DIR}/kernel-dhcpv6.o")
set(DHCPV6_TEST "${OUT_DIR}/dhcpv6-tests.bin")
set(KERNEL_AUDIO "${OUT_DIR}/kernel-audio.o")
set(KERNEL_AC97 "${OUT_DIR}/kernel-ac97.o")
set(KERNEL_USB "${OUT_DIR}/kernel-usb.o")
set(KERNEL_XHCI "${OUT_DIR}/kernel-xhci.o")
set(KERNEL_ACPI "${OUT_DIR}/kernel-acpi.o")
set(KERNEL_SMP "${OUT_DIR}/kernel-smp.o")
set(PHASE18_TEST "${OUT_DIR}/phase18-tests.bin")
set(NET_INTERFACE_TEST "${OUT_DIR}/network-interface-tests.bin")
set(USER_ABI_OBJECT "${OUT_DIR}/user-syscall-abi.o")
set(SYSCALL_TEST "${OUT_DIR}/syscall-tests.bin")
set(SECURITY_TEST "${OUT_DIR}/security-tests.bin")
set(PMM_TEST "${OUT_DIR}/physical-memory-tests.bin")
set(VMM_TEST "${OUT_DIR}/virtual-memory-tests.bin")
set(HEAP_TEST "${OUT_DIR}/kernel-heap-tests.bin")
set(SCHEDULER_TEST "${OUT_DIR}/scheduler-tests.bin")
set(ZDF_TEST "${OUT_DIR}/zdf-tests.bin")
set(PCI_TEST "${OUT_DIR}/pci-tests.bin")
set(BLOCK_TEST "${OUT_DIR}/block-device-tests.bin")
set(FILESYSTEM_TEST "${OUT_DIR}/filesystem-tests.bin")
set(IO_TEST "${OUT_DIR}/io-tests.bin")
set(RUNTIME_TEST "${OUT_DIR}/runtime-tests.bin")
set(KERNEL_ASM "${OUT_DIR}/entry.o")
set(KERNEL_AP_TRAMPOLINE "${OUT_DIR}/ap-trampoline.o")
set(ABI_ASM "${OUT_DIR}/abi_probe.o")
set(ABI_TEST "${OUT_DIR}/abi-tests.bin")
set(KERNEL_ELF "${OUT_DIR}/zenith.elf")
set(ZBL_CPP "${OUT_DIR}/zbl.obj")
set(ZBL_ASM "${OUT_DIR}/handoff.obj")
set(BOOT_EFI "${OUT_DIR}/BOOTX64.EFI")
set(USER_FLAGS --target=x86_64-unknown-elf -std=c++20 -O2 -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-exceptions -fno-rtti -fno-stack-protector -mno-red-zone -Wall -Wextra -Werror -I${CMAKE_CURRENT_SOURCE_DIR}/include)
set(KERNEL_FLAGS --target=x86_64-unknown-elf -std=c++20 -O2 -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-exceptions -fno-rtti -fno-stack-protector -fno-threadsafe-statics -fno-use-cxa-atexit -fno-unwind-tables -fno-asynchronous-unwind-tables -mno-red-zone -mno-mmx -mno-sse -mno-sse2 -mcmodel=kernel -Wall -Wextra -Werror -I${CMAKE_CURRENT_SOURCE_DIR}/include)
set(KERNEL_NML_DEMO_OBJ "")
set(KERNEL_NML_DEMO_LINK_ARGS "")
set(KERNEL_NML_DEMO_DEPENDS "")
if(DEFINED ZENITH_NML_DEMO_ELF AND EXISTS "${ZENITH_NML_DEMO_ELF}")
 set(NML_DEMO_ASM "${OUT_DIR}/nml-demo-blob.S")
 set(KERNEL_NML_DEMO_OBJ "${OUT_DIR}/nml-demo-blob.o")
 file(WRITE "${NML_DEMO_ASM}" ".section .rodata.nml_demo,\"a\",@progbits\n.balign 16\n.global zenith_nml_demo_start\n.global zenith_nml_demo_end\nzenith_nml_demo_start:\n.incbin \"${ZENITH_NML_DEMO_ELF}\"\nzenith_nml_demo_end:\n")
 add_custom_command(OUTPUT "${KERNEL_NML_DEMO_OBJ}"
  COMMAND "${CLANGXX}" -c "${NML_DEMO_ASM}" -o "${KERNEL_NML_DEMO_OBJ}"
  DEPENDS "${NML_DEMO_ASM}" "${ZENITH_NML_DEMO_ELF}" VERBATIM)
 set(KERNEL_NML_DEMO_LINK_ARGS "${KERNEL_NML_DEMO_OBJ}")
 set(KERNEL_NML_DEMO_DEPENDS "${KERNEL_NML_DEMO_OBJ}")
 list(APPEND KERNEL_FLAGS -DZENITH_HAS_NML_DEMO=1)
endif()
add_custom_command(OUTPUT "${KERNEL_CPP}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/core/kernel.cpp" -o "${KERNEL_CPP}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/core/kernel.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/physical.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/virtual.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/heap.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/scheduler.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/spinlock.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/registers.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/device.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/serial.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/pci.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/apic.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/power/acpi.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/smp/topology.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/abi/boot_info.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/graphics/framebuffer.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/input/events.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/input/abi.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/network/e1000.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/network/interface.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/usb/xhci.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/audio/ac97.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/storage/block.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/filesystem/vfs.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/filesystem/zenithfs.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/io/io.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/process/process.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/process/elf.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/process/user_smoke_elf.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_RUNTIME}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/runtime/memory.cpp" -o "${KERNEL_RUNTIME}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/runtime/memory.cpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_INTERRUPTS}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/interrupts/interrupts.cpp" -o "${KERNEL_INTERRUPTS}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/interrupts/interrupts.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/interrupts.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/apic.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/virtual.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/context.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/scheduler.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/registers.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/process/process.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/graphics/framebuffer.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/graphics/abi.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_PMM}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/physical.cpp" -o "${KERNEL_PMM}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/physical.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/physical.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/abi/boot_info.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/spinlock.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_VMM}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/virtual.cpp" -o "${KERNEL_VMM}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/virtual.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/virtual.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/physical.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/registers.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/spinlock.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_HEAP}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/heap.cpp" -o "${KERNEL_HEAP}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/heap.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/heap.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_SCHEDULER}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/scheduler/scheduler.cpp" -o "${KERNEL_SCHEDULER}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/scheduler/scheduler.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/scheduler.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/context.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/registers.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/input/events.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_ZDF}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/drivers/core/framework.cpp" -o "${KERNEL_ZDF}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/drivers/core/framework.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/device.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_PCI}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/pci.cpp" -o "${KERNEL_PCI}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/pci.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/pci.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_APIC}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/apic.cpp" -o "${KERNEL_APIC}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/apic.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/apic.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/registers.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/virtual.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_UART}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/drivers/serial/uart16550.cpp" -o "${KERNEL_UART}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/drivers/serial/uart16550.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/serial.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/device.hpp" VERBATIM)

add_custom_command(OUTPUT "${KERNEL_VFS}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/filesystem/vfs/vfs.cpp" -o "${KERNEL_VFS}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/filesystem/vfs/vfs.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/filesystem/vfs.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/spinlock.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_ZENITHFS}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/filesystem/zenithfs/zenithfs.cpp" -o "${KERNEL_ZENITHFS}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/filesystem/zenithfs/zenithfs.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/filesystem/zenithfs.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/storage/block.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/spinlock.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_IO}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/io/io.cpp" -o "${KERNEL_IO}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/io/io.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/security/security.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/io/io.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/security/security.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/spinlock.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_SECURITY}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/security/security.cpp" -o "${KERNEL_SECURITY}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/security/security.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/security/security.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/spinlock.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_PROCESS}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/process/process.cpp" -o "${KERNEL_PROCESS}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/process/process.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/process/process.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/process/elf.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/physical.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/virtual.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/scheduler.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/security/security.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/registers.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_PROCESS_ELF}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/process/elf.cpp" -o "${KERNEL_PROCESS_ELF}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/process/elf.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/process/elf.hpp" VERBATIM)
add_custom_command(OUTPUT "${USER_ABI_OBJECT}"
 COMMAND "${CLANGXX}" ${USER_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/process/user_abi_compile.cpp" -o "${USER_ABI_OBJECT}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/process/user_abi_compile.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/user/syscall.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/types.hpp" VERBATIM)
add_custom_target(user-abi-library-tests ALL DEPENDS "${USER_ABI_OBJECT}")
add_custom_command(OUTPUT "${KERNEL_NETWORK}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/packet.cpp" -o "${KERNEL_NETWORK}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/packet.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/network/packet.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_NETWORK_STACK}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/stack.cpp" -o "${KERNEL_NETWORK_STACK}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/stack.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/network/stack.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/network/packet.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_E1000}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/drivers/network/e1000.cpp" -o "${KERNEL_E1000}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/drivers/network/e1000.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/network/e1000.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/pci.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/physical.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_NET_INTERFACE}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/interface.cpp" -o "${KERNEL_NET_INTERFACE}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/interface.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/network/interface.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/network/stack.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/network/e1000.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_DHCPV6}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/dhcpv6.cpp" -o "${KERNEL_DHCPV6}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/dhcpv6.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/network/dhcpv6.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_AUDIO}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/audio/pcm.cpp" -o "${KERNEL_AUDIO}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/audio/pcm.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/audio/pcm.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_AC97}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/drivers/audio/ac97.cpp" -o "${KERNEL_AC97}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/drivers/audio/ac97.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/audio/ac97.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/pci.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/physical.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_USB}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/usb/descriptors.cpp" -o "${KERNEL_USB}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/usb/descriptors.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/usb/descriptors.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/storage/block.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_XHCI}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/drivers/usb/xhci.cpp" -o "${KERNEL_XHCI}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/drivers/usb/xhci.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/usb/xhci.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/pci.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/physical.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/virtual.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/usb/descriptors.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_ACPI}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/power/acpi.cpp" -o "${KERNEL_ACPI}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/power/acpi.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/power/acpi.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_SMP}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/smp/topology.cpp" -o "${KERNEL_SMP}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/smp/topology.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/smp/topology.hpp" VERBATIM)
add_custom_command(OUTPUT "${PHASE18_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -I${CMAKE_CURRENT_SOURCE_DIR}/include
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/phase18/advanced_resources_test.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/packet.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/stack.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/audio/pcm.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/usb/descriptors.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/power/acpi.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/smp/topology.cpp" -o "${PHASE18_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/phase18/advanced_resources_test.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/packet.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/stack.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/audio/pcm.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/usb/descriptors.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/power/acpi.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/smp/topology.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/virtual.hpp" VERBATIM)
add_custom_target(phase18-tests ALL DEPENDS "${PHASE18_TEST}")
add_custom_command(OUTPUT "${NET_INTERFACE_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O1 -g -fsanitize=address -fno-omit-frame-pointer -DZENITH_NETWORK_HOST_TEST=1 -DZENITH_SYNCHRONIZATION_HOST_TEST=1 -Wall -Wextra -Werror -I${CMAKE_CURRENT_SOURCE_DIR}/include
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/network/interface_test.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/interface.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/packet.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/stack.cpp" -o "${NET_INTERFACE_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/network/interface_test.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/interface.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/packet.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/stack.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/network/interface.hpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/network/e1000.hpp" VERBATIM)
add_custom_target(network-interface-tests ALL DEPENDS "${NET_INTERFACE_TEST}")
add_custom_command(OUTPUT "${DHCPV6_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -I${CMAKE_CURRENT_SOURCE_DIR}/include "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/network/dhcpv6_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/dhcpv6.cpp" -o "${DHCPV6_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/network/dhcpv6_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/network/dhcpv6.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/network/dhcpv6.hpp" VERBATIM)
add_custom_target(dhcpv6-tests ALL DEPENDS "${DHCPV6_TEST}")


add_custom_command(OUTPUT "${PROCESS_ELF_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -I${CMAKE_CURRENT_SOURCE_DIR}/include -I${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/process "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/process/elf_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/process/elf.cpp" -o "${PROCESS_ELF_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/process/elf_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/process/user_smoke_elf.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/process/elf.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/process/elf.hpp" VERBATIM)
add_custom_target(process-elf-tests ALL DEPENDS "${PROCESS_ELF_TEST}")
add_custom_command(OUTPUT "${KERNEL_SYSCALL}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/syscall/syscall.cpp" -o "${KERNEL_SYSCALL}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/syscall/syscall.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/syscall/syscall.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/scheduler.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/process/process.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/graphics/framebuffer.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/graphics/abi.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/input/events.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/input/abi.hpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_GRAPHICS}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/graphics/framebuffer.cpp" -o "${KERNEL_GRAPHICS}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/graphics/framebuffer.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/graphics/framebuffer.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/graphics/abi.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/process/process.hpp" VERBATIM)
add_custom_target(graphics-kernel-object DEPENDS "${KERNEL_GRAPHICS}")
add_custom_command(OUTPUT "${KERNEL_INPUT}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/input/events.cpp" -o "${KERNEL_INPUT}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/input/events.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/input/events.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/input/abi.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/spinlock.hpp" VERBATIM)
add_custom_target(input-kernel-object DEPENDS "${KERNEL_INPUT}")
add_custom_command(OUTPUT "${INPUT_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -DZENITH_SYNCHRONIZATION_HOST_TEST -I${CMAKE_CURRENT_SOURCE_DIR}/include "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/input/events_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/input/events.cpp" -o "${INPUT_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/input/events_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/input/events.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/input/events.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/input/abi.hpp" VERBATIM)
add_custom_target(input-tests ALL DEPENDS "${INPUT_TEST}")
add_custom_target(kernel-core-object DEPENDS "${KERNEL_CPP}")
add_custom_target(syscall-kernel-object DEPENDS "${KERNEL_SYSCALL}")
add_custom_command(OUTPUT "${KERNEL_INTERRUPTS_ASM}"
 COMMAND "${NASM}" -f elf64 "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/interrupts/interrupts.asm" -o "${KERNEL_INTERRUPTS_ASM}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/interrupts/interrupts.asm" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_ASM}"
 COMMAND "${NASM}" -f elf64 "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/boot/entry.asm" -o "${KERNEL_ASM}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/boot/entry.asm" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_AP_TRAMPOLINE}"
 COMMAND "${NASM}" -f elf64 "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/smp/ap_trampoline.asm" -o "${KERNEL_AP_TRAMPOLINE}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/smp/ap_trampoline.asm" VERBATIM)
add_custom_command(OUTPUT "${ABI_ASM}"
 COMMAND "${NASM}" -f elf64 "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/abi/call_probe.asm" -o "${ABI_ASM}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/abi/call_probe.asm" VERBATIM)
add_custom_command(OUTPUT "${ABI_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -no-pie -I${CMAKE_CURRENT_SOURCE_DIR}/include "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/abi/abi_test.cpp" "${ABI_ASM}" -o "${ABI_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/abi/abi_test.cpp" "${ABI_ASM}" VERBATIM)
add_custom_target(abi-tests ALL DEPENDS "${ABI_TEST}")
add_custom_command(OUTPUT "${KERNEL_ELF}"
 COMMAND "${LLD}" -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -T "${CMAKE_CURRENT_SOURCE_DIR}/linker/x86_64.ld" -Map=${OUT_DIR}/zenith.map "${KERNEL_ASM}" "${KERNEL_AP_TRAMPOLINE}" "${ABI_ASM}" "${KERNEL_CPP}" "${KERNEL_RUNTIME}" "${KERNEL_INTERRUPTS}" "${KERNEL_INTERRUPTS_ASM}" "${KERNEL_PMM}" "${KERNEL_VMM}" "${KERNEL_HEAP}" "${KERNEL_SCHEDULER}" "${KERNEL_ZDF}" "${KERNEL_PCI}" "${KERNEL_APIC}" "${KERNEL_UART}" "${KERNEL_VFS}" "${KERNEL_ZENITHFS}" "${KERNEL_IO}" "${KERNEL_SECURITY}" "${KERNEL_SYSCALL}" "${KERNEL_GRAPHICS}" "${KERNEL_INPUT}" ${KERNEL_NML_DEMO_LINK_ARGS} "${KERNEL_PROCESS}" "${KERNEL_PROCESS_ELF}" "${KERNEL_NETWORK}" "${KERNEL_NETWORK_STACK}" "${KERNEL_E1000}" "${KERNEL_NET_INTERFACE}" "${KERNEL_DHCPV6}" "${KERNEL_AUDIO}" "${KERNEL_AC97}" "${KERNEL_USB}" "${KERNEL_XHCI}" "${KERNEL_ACPI}" "${KERNEL_SMP}" -o "${KERNEL_ELF}"
 DEPENDS "${KERNEL_ASM}" "${KERNEL_AP_TRAMPOLINE}" "${ABI_ASM}" "${KERNEL_CPP}" "${KERNEL_RUNTIME}" "${KERNEL_INTERRUPTS}" "${KERNEL_INTERRUPTS_ASM}" "${KERNEL_PMM}" "${KERNEL_VMM}" "${KERNEL_HEAP}" "${KERNEL_SCHEDULER}" "${KERNEL_ZDF}" "${KERNEL_PCI}" "${KERNEL_APIC}" "${KERNEL_UART}" "${KERNEL_VFS}" "${KERNEL_ZENITHFS}" "${KERNEL_IO}" "${KERNEL_SECURITY}" "${KERNEL_SYSCALL}" "${KERNEL_GRAPHICS}" "${KERNEL_INPUT}" ${KERNEL_NML_DEMO_DEPENDS} "${KERNEL_PROCESS}" "${KERNEL_PROCESS_ELF}" "${KERNEL_NETWORK}" "${KERNEL_NETWORK_STACK}" "${KERNEL_E1000}" "${KERNEL_NET_INTERFACE}" "${KERNEL_DHCPV6}" "${KERNEL_AUDIO}" "${KERNEL_AC97}" "${KERNEL_USB}" "${KERNEL_XHCI}" "${KERNEL_ACPI}" "${KERNEL_SMP}" "${CMAKE_CURRENT_SOURCE_DIR}/linker/x86_64.ld" VERBATIM)
set(ZBL_FLAGS --target=x86_64-pc-windows-msvc -std=c++20 -O2 -ffreestanding -fno-builtin -fno-exceptions -fno-rtti -fno-stack-protector -fno-threadsafe-statics -fno-use-cxa-atexit -mno-red-zone -Wall -Wextra -Werror -I${CMAKE_CURRENT_SOURCE_DIR}/include -I${CMAKE_CURRENT_SOURCE_DIR}/boot/zbl/include)
add_custom_command(OUTPUT "${ZBL_CPP}"
 COMMAND "${CLANGXX}" ${ZBL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/boot/zbl/source/main.cpp" -o "${ZBL_CPP}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/boot/zbl/source/main.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/boot/zbl/include/uefi.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/boot/zbl/include/elf_loader.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/abi/boot_info.hpp" VERBATIM)
add_custom_command(OUTPUT "${ZBL_ASM}"
 COMMAND "${NASM}" -f win64 "${CMAKE_CURRENT_SOURCE_DIR}/boot/zbl/source/handoff.asm" -o "${ZBL_ASM}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/boot/zbl/source/handoff.asm" VERBATIM)
add_custom_command(OUTPUT "${BOOT_EFI}"
 COMMAND "${LLD_LINK}" /nologo /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:${BOOT_EFI} "${ZBL_CPP}" "${ZBL_ASM}"
 DEPENDS "${ZBL_CPP}" "${ZBL_ASM}" VERBATIM)
add_custom_target(kernel ALL DEPENDS "${KERNEL_ELF}")
add_custom_target(bootloader ALL DEPENDS "${BOOT_EFI}")
add_custom_target(artifacts ALL DEPENDS "${KERNEL_ELF}" "${BOOT_EFI}")
add_custom_command(OUTPUT "${OUT_DIR}/elf-loader-tests.bin"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror "${CMAKE_CURRENT_SOURCE_DIR}/boot/zbl/tests/elf_loader_test.cpp" -o "${OUT_DIR}/elf-loader-tests.bin"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/boot/zbl/tests/elf_loader_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/boot/zbl/include/elf_loader.hpp" VERBATIM)
add_custom_target(elf-loader-tests ALL DEPENDS "${OUT_DIR}/elf-loader-tests.bin")
add_custom_command(OUTPUT "${RUNTIME_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -fno-builtin -Wall -Wextra -Werror "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/core/runtime_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/runtime/memory.cpp" -o "${RUNTIME_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/core/runtime_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/runtime/memory.cpp" VERBATIM)
add_custom_target(runtime-tests ALL DEPENDS "${RUNTIME_TEST}")
add_custom_command(OUTPUT "${PMM_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -DZENITH_SYNCHRONIZATION_HOST_TEST "-I${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/mm/physical_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/physical.cpp" -o "${PMM_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/mm/physical_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/physical.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/physical.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/spinlock.hpp" VERBATIM)
add_custom_target(physical-memory-tests ALL DEPENDS "${PMM_TEST}")
add_custom_command(OUTPUT "${VMM_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -DZENITH_VMM_HOST_TEST -DZENITH_SYNCHRONIZATION_HOST_TEST "-I${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/mm/virtual_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/virtual.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/physical.cpp" -o "${VMM_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/mm/virtual_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/virtual.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/physical.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/spinlock.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/virtual.hpp" VERBATIM)
add_custom_target(virtual-memory-tests ALL DEPENDS "${VMM_TEST}")
add_custom_command(OUTPUT "${HEAP_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror "-I${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/mm/heap_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/heap.cpp" -o "${HEAP_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/mm/heap_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/mm/heap.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/mm/heap.hpp" VERBATIM)
add_custom_target(kernel-heap-tests ALL DEPENDS "${HEAP_TEST}")
add_custom_command(OUTPUT "${SCHEDULER_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -DZENITH_SCHEDULER_HOST_TEST -DZENITH_SYNCHRONIZATION_HOST_TEST "-I${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/scheduler/scheduler_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/scheduler/scheduler.cpp" -o "${SCHEDULER_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/scheduler/scheduler_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/scheduler/scheduler.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/scheduler.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/spinlock.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/registers.hpp" VERBATIM)
add_custom_target(scheduler-tests ALL DEPENDS "${SCHEDULER_TEST}")
add_custom_command(OUTPUT "${ZDF_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -I${CMAKE_CURRENT_SOURCE_DIR}/include "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/drivers/zdf_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/drivers/core/framework.cpp" -o "${ZDF_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/drivers/zdf_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/drivers/core/framework.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/drivers/device.hpp" VERBATIM)
add_custom_target(zdf-tests ALL DEPENDS "${ZDF_TEST}")
add_custom_command(OUTPUT "${PCI_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -DZENITH_PCI_HOST_TEST -I${CMAKE_CURRENT_SOURCE_DIR}/include "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/drivers/pci_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/pci.cpp" -o "${PCI_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/drivers/pci_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/pci.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/arch/x86_64/pci.hpp" VERBATIM)
add_custom_target(pci-tests ALL DEPENDS "${PCI_TEST}")

add_custom_command(OUTPUT "${BLOCK_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror "-I${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/filesystem/block_test.cpp" -o "${BLOCK_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/filesystem/block_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/storage/block.hpp" VERBATIM)
add_custom_target(block-device-tests ALL DEPENDS "${BLOCK_TEST}")
add_custom_command(OUTPUT "${FILESYSTEM_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -DZENITH_SYNCHRONIZATION_HOST_TEST "-I${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/filesystem/filesystem_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/filesystem/vfs/vfs.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/filesystem/zenithfs/zenithfs.cpp" -o "${FILESYSTEM_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/filesystem/filesystem_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/filesystem/vfs/vfs.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/filesystem/zenithfs/zenithfs.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/filesystem/vfs.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/filesystem/zenithfs.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/storage/block.hpp" VERBATIM)
add_custom_target(filesystem-tests ALL DEPENDS "${FILESYSTEM_TEST}")
add_custom_command(OUTPUT "${IO_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -DZENITH_SYNCHRONIZATION_HOST_TEST "-I${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/io/io_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/io/io.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/security/security.cpp" -o "${IO_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/io/io_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/io/io.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/io/io.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/kernel/spinlock.hpp" VERBATIM)
add_custom_target(io-tests ALL DEPENDS "${IO_TEST}")

add_custom_command(OUTPUT "${SECURITY_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -DZENITH_SYNCHRONIZATION_HOST_TEST "-I${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/security/security_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/security/security.cpp" -o "${SECURITY_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/security/security_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/security/security.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/security/security.hpp" VERBATIM)
add_custom_target(security-tests ALL DEPENDS "${SECURITY_TEST}")

add_custom_command(OUTPUT "${SYSCALL_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -DZENITH_SCHEDULER_HOST_TEST -DZENITH_SYNCHRONIZATION_HOST_TEST -I${CMAKE_CURRENT_SOURCE_DIR}/include "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/syscall/syscall_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/syscall/process_stub.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/syscall/syscall.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/graphics/framebuffer.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/input/events.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/scheduler/scheduler.cpp" -o "${SYSCALL_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/syscall/syscall_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/syscall/process_stub.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/syscall/syscall.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/graphics/framebuffer.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/scheduler/scheduler.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/graphics/framebuffer.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/graphics/abi.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/input/events.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/input/abi.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/process/process.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/syscall/syscall.hpp" VERBATIM)
add_custom_target(syscall-tests ALL DEPENDS "${SYSCALL_TEST}")
add_custom_command(OUTPUT "${GRAPHICS_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -I${CMAKE_CURRENT_SOURCE_DIR}/include "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/syscall/graphics_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/syscall/process_stub.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/graphics/framebuffer.cpp" -o "${GRAPHICS_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/syscall/graphics_test.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/syscall/process_stub.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/graphics/framebuffer.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/graphics/framebuffer.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/graphics/abi.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/input/abi.hpp" "${CMAKE_CURRENT_SOURCE_DIR}/include/zenith/user/input.hpp" VERBATIM)
add_custom_target(graphics-tests ALL DEPENDS "${GRAPHICS_TEST}")

enable_testing()
add_test(NAME abi-contract-and-call-test COMMAND "${ABI_TEST}")
add_test(NAME framebuffer-presentation-test COMMAND "${GRAPHICS_TEST}")
add_test(NAME input-event-queue-test COMMAND "${INPUT_TEST}")
add_test(NAME elf-loader-parser-test COMMAND "${OUT_DIR}/elf-loader-tests.bin")
add_test(NAME freestanding-runtime-memory-test COMMAND "${RUNTIME_TEST}")
add_test(NAME physical-memory-manager-test COMMAND "${PMM_TEST}")
add_test(NAME virtual-memory-manager-test COMMAND "${VMM_TEST}")
add_test(NAME kernel-heap-manager-test COMMAND "${HEAP_TEST}")
add_test(NAME scheduler-and-spinlock-test COMMAND "${SCHEDULER_TEST}")
add_test(NAME zenith-driver-framework-test COMMAND "${ZDF_TEST}")
add_test(NAME pci-enumeration-test COMMAND "${PCI_TEST}")
add_test(NAME block-device-contract-test COMMAND "${BLOCK_TEST}")
add_test(NAME vfs-zenithfs-integration-test COMMAND "${FILESYSTEM_TEST}")
add_test(NAME generic-io-subsystem-test COMMAND "${IO_TEST}")
add_test(NAME zenith-security-policy-test COMMAND "${SECURITY_TEST}")
add_test(NAME syscall-abi-and-dispatch-test COMMAND "${SYSCALL_TEST}")
add_test(NAME user-elf64-validation-test COMMAND "${PROCESS_ELF_TEST}")
add_test(NAME phase18-advanced-resource-foundations COMMAND "${PHASE18_TEST}")
add_test(NAME ethernet-arp-icmpv4-runtime-test COMMAND "${NET_INTERFACE_TEST}")
add_test(NAME dhcpv6-message-codec-test COMMAND "${DHCPV6_TEST}")
add_test(NAME artifact-format-validation COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/validate-artifacts.py" "${KERNEL_ELF}" "${BOOT_EFI}")
add_custom_target(toolchain-info COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/scripts/toolchain-info.sh" USES_TERMINAL)
