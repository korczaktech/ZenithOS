cmake_minimum_required(VERSION 3.25)
project(ZenithOSDevelopmentEnvironment LANGUAGES NONE)
find_program(CLANGXX NAMES clang++ REQUIRED)
find_program(LLD NAMES ld.lld REQUIRED)
find_program(LLD_LINK NAMES lld-link REQUIRED)
find_program(NASM NAMES nasm REQUIRED)
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
set(OUT_DIR "${CMAKE_BINARY_DIR}")
set(KERNEL_CPP "${OUT_DIR}/kernel.o")
set(KERNEL_ASM "${OUT_DIR}/entry.o")
set(ABI_ASM "${OUT_DIR}/abi_probe.o")
set(ABI_TEST "${OUT_DIR}/abi-tests.bin")
set(KERNEL_ELF "${OUT_DIR}/zenith.elf")
set(BOOT_OBJ "${OUT_DIR}/uefi-smoke.obj")
set(BOOT_EFI "${OUT_DIR}/BOOTX64.EFI")
set(KERNEL_FLAGS --target=x86_64-unknown-elf -std=c++20 -O2 -ffreestanding -fno-builtin -fno-pic -fno-pie -fno-exceptions -fno-rtti -fno-stack-protector -fno-threadsafe-statics -fno-use-cxa-atexit -fno-unwind-tables -fno-asynchronous-unwind-tables -mno-red-zone -mno-mmx -mno-sse -mno-sse2 -mcmodel=kernel -Wall -Wextra -Werror -I"${CMAKE_CURRENT_SOURCE_DIR}/include")
add_custom_command(OUTPUT "${KERNEL_CPP}"
 COMMAND "${CLANGXX}" ${KERNEL_FLAGS} -c "${CMAKE_CURRENT_SOURCE_DIR}/kernel/core/kernel.cpp" -o "${KERNEL_CPP}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/core/kernel.cpp" VERBATIM)
add_custom_command(OUTPUT "${KERNEL_ASM}"
 COMMAND "${NASM}" -f elf64 "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/boot/entry.asm" -o "${KERNEL_ASM}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/boot/entry.asm" VERBATIM)
add_custom_command(OUTPUT "${ABI_ASM}"
 COMMAND "${NASM}" -f elf64 "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/abi/call_probe.asm" -o "${ABI_ASM}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/arch/x86_64/abi/call_probe.asm" VERBATIM)
add_custom_command(OUTPUT "${ABI_TEST}"
 COMMAND "${CLANGXX}" -std=c++20 -O2 -Wall -Wextra -Werror -no-pie -I"${CMAKE_CURRENT_SOURCE_DIR}/include" "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/abi/abi_test.cpp" "${ABI_ASM}" -o "${ABI_TEST}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/kernel/tests/abi/abi_test.cpp" "${ABI_ASM}" VERBATIM)
add_custom_target(abi-tests ALL DEPENDS "${ABI_TEST}")
add_custom_command(OUTPUT "${KERNEL_ELF}"
 COMMAND "${LLD}" -m elf_x86_64 -nostdlib -static -z max-page-size=0x1000 -T "${CMAKE_CURRENT_SOURCE_DIR}/linker/x86_64.ld" -Map="${OUT_DIR}/zenith.map" "${KERNEL_ASM}" "${ABI_ASM}" "${KERNEL_CPP}" -o "${KERNEL_ELF}"
 DEPENDS "${KERNEL_ASM}" "${ABI_ASM}" "${KERNEL_CPP}" "${CMAKE_CURRENT_SOURCE_DIR}/linker/x86_64.ld" VERBATIM)
add_custom_command(OUTPUT "${BOOT_OBJ}"
 COMMAND "${CLANGXX}" --target=x86_64-pc-windows-msvc -std=c++20 -O2 -ffreestanding -fno-exceptions -fno-rtti -fno-stack-protector -fno-threadsafe-statics -fno-use-cxa-atexit -mno-red-zone -Wall -Wextra -Werror -c "${CMAKE_CURRENT_SOURCE_DIR}/boot/zbl/source/uefi_smoke.cpp" -o "${BOOT_OBJ}"
 DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/boot/zbl/source/uefi_smoke.cpp" VERBATIM)
add_custom_command(OUTPUT "${BOOT_EFI}"
 COMMAND "${LLD_LINK}" /nologo /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:"${BOOT_EFI}" "${BOOT_OBJ}"
 DEPENDS "${BOOT_OBJ}" VERBATIM)
add_custom_target(kernel ALL DEPENDS "${KERNEL_ELF}")
add_custom_target(bootloader ALL DEPENDS "${BOOT_EFI}")
add_custom_target(artifacts ALL DEPENDS "${KERNEL_ELF}" "${BOOT_EFI}")
enable_testing()
add_test(NAME abi-contract-and-call-test COMMAND "${ABI_TEST}")
add_test(NAME artifact-format-validation COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/validate-artifacts.py" "${KERNEL_ELF}" "${BOOT_EFI}")
add_custom_target(toolchain-info COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/scripts/toolchain-info.sh" USES_TERMINAL)
