#include <zenith/arch/x86_64/registers.hpp>
#include <zenith/arch/x86_64/interrupts.hpp>
#include <zenith/mm/physical.hpp>
#include <zenith/abi/boot_info.hpp>
#include <zenith/types.hpp>

using InitFunction = void (*)();
extern "C" {
extern InitFunction __preinit_array_start[];
extern InitFunction __preinit_array_end[];
extern InitFunction __init_array_start[];
extern InitFunction __init_array_end[];
}

namespace {
using zenith::u64;
using zenith::u32;
using zenith::u16;

volatile u64 bss_probe;
volatile u64 data_probe = 0x5A454E4954484441ULL;

inline void debugcon_write(char c) {
    constexpr u16 port = 0x00E9;
    asm volatile("outb %0,%1" :: "a"(c), "Nd"(port));
}

void debugcon_write(const char* text) {
    while (*text != '\0') debugcon_write(*text++);
}

[[noreturn]] void halt() {
    zenith::arch::x86_64::halt_forever();
}

[[noreturn]] void panic(const char* reason) {
    debugcon_write("ZENITH_PANIC: ");
    debugcon_write(reason);
    debugcon_write("\n");
    halt();
}

bool add_overflow(u64 a, u64 b, u64& result) {
    result = a + b;
    return result < a;
}

bool canonical(u64 address) {
    const u64 upper = address >> 48;
    const bool sign = ((address >> 47) & 1) != 0;
    return sign ? upper == 0xFFFF : upper == 0;
}

bool validate_cpu_state() {
    const u64 cr0 = zenith::arch::x86_64::read_cr0();
    const u64 cr4 = zenith::arch::x86_64::read_cr4();
    const u64 flags = zenith::arch::x86_64::read_rflags();
    u16 x87_control = 0;
    u32 mxcsr = 0;
    asm volatile("fnstcw %0" : "=m"(x87_control));
    asm volatile("stmxcsr %0" : "=m"(mxcsr));
    if ((cr0 & ((1ULL << 1) | (1ULL << 5))) != ((1ULL << 1) | (1ULL << 5))) return false;
    if (cr0 & ((1ULL << 2) | (1ULL << 3))) return false;
    if ((cr4 & ((1ULL << 9) | (1ULL << 10))) != ((1ULL << 9) | (1ULL << 10))) return false;
    if (cr4 & (1ULL << 18)) return false;
    if (flags & ((1ULL << 9) | (1ULL << 10))) return false;
    return x87_control == 0x037F && mxcsr == 0x1F80;
}

bool validate_boot_info(const zenith::abi::BootInfo* info) {
    if (!info || reinterpret_cast<u64>(info) > 0xFFFFFFFFULL) return false;
    if (info->magic != zenith::abi::kBootInfoMagic ||
        info->version_major != zenith::abi::kBootInfoMajor ||
        info->header_size != sizeof(zenith::abi::BootInfo) ||
        info->total_size < sizeof(zenith::abi::BootInfo)) return false;

    if (!info->memory_map_address || info->memory_map_address > 0xFFFFFFFFULL ||
        info->memory_map_count == 0 || info->memory_map_count > 4096 ||
        info->memory_map_entry_size != sizeof(zenith::abi::MemoryMapEntry)) return false;

    if (!info->kernel_segments_address || info->kernel_segments_address > 0xFFFFFFFFULL ||
        info->kernel_segment_count == 0 || info->kernel_segment_count > 32) return false;

    u64 map_end = 0;
    u64 segments_end = 0;
    u64 boot_info_end = 0;
    if (add_overflow(info->memory_map_address,
                     info->memory_map_count * sizeof(zenith::abi::MemoryMapEntry), map_end) ||
        add_overflow(info->kernel_segments_address,
                     static_cast<u64>(info->kernel_segment_count) * sizeof(zenith::abi::KernelSegment), segments_end) ||
        add_overflow(reinterpret_cast<u64>(info), sizeof(zenith::abi::BootInfo), boot_info_end) ||
        map_end > 0x100000000ULL || segments_end > 0x100000000ULL ||
        boot_info_end > 0x100000000ULL) return false;

    auto* map = reinterpret_cast<const zenith::abi::MemoryMapEntry*>(info->memory_map_address);
    for (u64 i = 0; i < info->memory_map_count; ++i) {
        u64 end = 0;
        if (map[i].length == 0 || add_overflow(map[i].base, map[i].length, end)) return false;
        if (static_cast<u32>(map[i].type) > static_cast<u32>(zenith::abi::MemoryType::BadMemory)) return false;
    }

    auto* segments = reinterpret_cast<const zenith::abi::KernelSegment*>(info->kernel_segments_address);
    for (u32 i = 0; i < info->kernel_segment_count; ++i) {
        u64 end = 0;
        if (!segments[i].virtual_address || !segments[i].physical_address ||
            !segments[i].mapped_size || !canonical(segments[i].virtual_address) ||
            add_overflow(segments[i].virtual_address, segments[i].mapped_size, end)) return false;
        if ((segments[i].flags & 0x3U) == 0x3U) return false;
    }
    return true;
}

void run_array(InitFunction* begin, InitFunction* end) {
    for (auto* current = begin; current < end; ++current) {
        if (*current) (*current)();
    }
}

void run_global_constructors() {
    run_array(__preinit_array_start, __preinit_array_end);
    run_array(__init_array_start, __init_array_end);
}
}

extern "C" zenith::u64 zenith_abi_test_target(zenith::u64 a, zenith::u64 b, zenith::u64 c) {
    return a + b + c;
}

extern "C" int zenith_abi_self_test();

extern "C" [[noreturn]] void kernel_main(void* boot_info) {
    if (!validate_boot_info(static_cast<const zenith::abi::BootInfo*>(boot_info))) {
        panic("BOOTINFO_INVALID");
    }
    debugcon_write("ZENITH_BOOTINFO_PASS\n");

    if (!validate_cpu_state()) panic("CPU_STATE_INVALID");
    debugcon_write("ZENITH_CPU_STATE_PASS\n");

    if (bss_probe != 0) panic("BSS_NOT_ZEROED");
    bss_probe = 0x5A454E4954484253ULL;
    debugcon_write("ZENITH_BSS_PASS\n");

    if (data_probe != 0x5A454E4954484441ULL) panic("DATA_NOT_INITIALIZED");
    debugcon_write("ZENITH_DATA_PASS\n");

    run_global_constructors();
    debugcon_write("ZENITH_CXX_RUNTIME_PASS\n");

    if (zenith_abi_self_test() != 0) panic("ABI_SELF_TEST_FAILED");
    debugcon_write("ZENITH_ABI_PASS\n");

    const auto* boot = static_cast<const zenith::abi::BootInfo*>(boot_info);
    if (!zenith::mm::physical::initialize(boot)) panic("PMM_INITIALIZATION_FAILED");
    const auto pmm_before = zenith::mm::physical::statistics();
    const u64 frame = zenith::mm::physical::allocate_frame();
    if (frame == 0 || (frame & 0xFFFULL) != 0) panic("PMM_ALLOCATION_FAILED");
    if (!zenith::mm::physical::free_frame(frame)) panic("PMM_RELEASE_FAILED");
    if (zenith::mm::physical::statistics().free_frames != pmm_before.free_frames) panic("PMM_ACCOUNTING_FAILED");
    debugcon_write("ZENITH_PMM_READY\n");
    debugcon_write("ZENITH_PMM_SELF_TEST_PASS\n");

    zenith::arch::x86_64::zenith_interrupts_initialize();
    debugcon_write("ZENITH_IDT_PIC_PIT_READY\n");
    if (zenith::arch::x86_64::zenith_interrupt_self_test() != 0) panic("INTERRUPT_SELF_TEST_FAILED");
    debugcon_write("ZENITH_INTERRUPT_TEST_PASS\n");
    debugcon_write("ZENITH_KERNEL_ENTRY_READY\n");
    halt();
}
