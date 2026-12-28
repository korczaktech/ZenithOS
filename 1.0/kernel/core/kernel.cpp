#include <zenith/arch/x86_64/registers.hpp>
#include <zenith/arch/x86_64/interrupts.hpp>
#include <zenith/mm/physical.hpp>
#include <zenith/mm/virtual.hpp>
#include <zenith/mm/heap.hpp>
#include <zenith/kernel/scheduler.hpp>
#include <zenith/process/process.hpp>
#include <zenith/arch/x86_64/interrupts.hpp>
#include "../tests/process/user_smoke_elf.hpp"
#include <zenith/kernel/spinlock.hpp>
#include <zenith/abi/boot_info.hpp>
#include <zenith/drivers/device.hpp>
#include <zenith/drivers/serial.hpp>
#include <zenith/io/io.hpp>
#include <zenith/security/security.hpp>
#include <zenith/syscall/syscall.hpp>
#include <zenith/graphics/framebuffer.hpp>
#include <zenith/input/events.hpp>
#include <zenith/arch/x86_64/pci.hpp>
#include <zenith/arch/x86_64/apic.hpp>
#include <zenith/power/acpi.hpp>
#include <zenith/smp/topology.hpp>
#include <zenith/drivers/network/e1000.hpp>
#include <zenith/network/interface.hpp>
#include <zenith/drivers/usb/xhci.hpp>
#include <zenith/drivers/audio/ac97.hpp>
#include <zenith/storage/block.hpp>
#include <zenith/filesystem/vfs.hpp>
#include <zenith/filesystem/zenithfs.hpp>
#include <zenith/types.hpp>

using InitFunction = void (*)();
extern "C" zenith::u64 zenith_interrupt_timer_ticks();
#ifdef ZENITH_HAS_NML_DEMO
extern "C" const zenith::u8 zenith_nml_demo_start[];
extern "C" const zenith::u8 zenith_nml_demo_end[];
#endif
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
using zenith::u8;

volatile u64 bss_probe;

volatile u64 data_probe = 0x5A454E4954484441ULL;
constexpr u64 kFilesystemRamdiskSectors = 256;
alignas(4096) u8 filesystem_ramdisk[kFilesystemRamdiskSectors * 512]{};
zenith::storage::BlockStatus ramdisk_read(void* context, u64 lba, u32 count, void* output) {
    auto* bytes = static_cast<u8*>(context);
    if (!bytes || !output || lba >= kFilesystemRamdiskSectors ||
        count > kFilesystemRamdiskSectors - lba)
        return zenith::storage::BlockStatus::OutOfRange;
    auto* destination = static_cast<u8*>(output);
    const u64 length = static_cast<u64>(count) * 512;
    for (u64 i = 0; i < length; ++i) destination[i] = bytes[lba * 512 + i];
    return zenith::storage::BlockStatus::Success;
}
zenith::storage::BlockStatus ramdisk_write(void* context, u64 lba, u32 count, const void* input) {
    auto* bytes = static_cast<u8*>(context);
    if (!bytes || !input || lba >= kFilesystemRamdiskSectors ||
        count > kFilesystemRamdiskSectors - lba)
        return zenith::storage::BlockStatus::OutOfRange;
    const auto* source = static_cast<const u8*>(input);
    const u64 length = static_cast<u64>(count) * 512;
    for (u64 i = 0; i < length; ++i) bytes[lba * 512 + i] = source[i];
    return zenith::storage::BlockStatus::Success;
}
zenith::storage::BlockStatus ramdisk_flush(void*) {
    asm volatile("mfence" ::: "memory");
    return zenith::storage::BlockStatus::Success;
}

inline void debugcon_write(char c) {
    constexpr u16 port = 0x00E9;
    asm volatile("outb %0,%1" :: "a"(c), "Nd"(port));
}

void debugcon_write(const char* text) {
    while (*text != '\0') debugcon_write(*text++);
}

#ifdef ZENITH_HAS_NML_DEMO
void debugcon_write_u64(u64 value) {
    char digits[20];
    u32 count = 0;
    do {
        digits[count++] = static_cast<char>('0' + (value % 10));
        value /= 10;
    } while (value && count < sizeof(digits));
    while (count) debugcon_write(digits[--count]);
}
#endif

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

zenith::storage::BlockDevice platform_usb_storage{};
bool platform_usb_storage_valid=false;
zenith::power::acpi::FadtInfo platform_fadt{};
bool platform_fadt_valid=false;
bool platform_s5_valid=false;
u8 platform_s5_type_a=0;
u8 platform_s5_type_b=0;
zenith::power::acpi::IoApic platform_ioapics[16]{};
u32 platform_ioapic_count=0;
zenith::power::acpi::Processor platform_processors[zenith::smp::kMaximumCpus]{};
u32 platform_processor_count=0;
u32 read_le32(const u8* p) {
    return static_cast<u32>(p[0])|(static_cast<u32>(p[1])<<8)|
           (static_cast<u32>(p[2])<<16)|(static_cast<u32>(p[3])<<24);
}
u64 read_le64(const u8* p) {
    return static_cast<u64>(read_le32(p))|(static_cast<u64>(read_le32(p+4))<<32);
}
bool collect_acpi_processor(void* context,const zenith::power::acpi::Processor& processor) {
    auto* count=static_cast<u32*>(context);
    if(!count||*count>=zenith::smp::kMaximumCpus) return false;
    platform_processors[(*count)++]=processor;
    return true;
}
bool collect_acpi_ioapic(void*,const zenith::power::acpi::IoApic& ioapic) {
    if(platform_ioapic_count>=16) return false;
    platform_ioapics[platform_ioapic_count++]=ioapic;
    return true;
}
bool initialize_acpi_and_smp(const zenith::abi::BootInfo* boot) {
    if(!boot||!boot->rsdp_physical_address||boot->rsdp_physical_address>=0x100000000ULL)
        return false;
    const auto* rsdp=reinterpret_cast<const u8*>(boot->rsdp_physical_address);
    zenith::power::acpi::RsdpInfo rsdp_info{};
    if(zenith::power::acpi::validate_rsdp(rsdp,36,&rsdp_info)!=zenith::power::acpi::Status::Success)
        return false;
    u64 root_address=rsdp_info.xsdt_address;
    u32 entry_size=8;
    const char* root_signature="XSDT";
    if(!root_address||root_address>=0x100000000ULL) {
        root_address=rsdp_info.rsdt_address;
        entry_size=4;
        root_signature="RSDT";
    }
    if(!root_address||root_address>=0x100000000ULL) return false;
    const auto* root=reinterpret_cast<const u8*>(root_address);
    const u32 root_length=read_le32(root+4);
    if(root_length<36||root_length>65536) return false;
    zenith::power::acpi::SdtInfo root_info{};
    if(zenith::power::acpi::validate_sdt(root,root_length,root_signature,&root_info)!=
       zenith::power::acpi::Status::Success||(root_length-36)%entry_size) return false;
    const u32 entries=(root_length-36)/entry_size;
    if(entries>256) return false;
    bool madt_found=false;
    platform_fadt_valid=false;
    platform_processor_count=0;
    platform_ioapic_count=0;
    for(u32 i=0;i<entries;++i) {
        const u8* entry=root+36+static_cast<u64>(i)*entry_size;
        const u64 address=entry_size==8?read_le64(entry):read_le32(entry);
        if(!address||address>=0x100000000ULL) continue;
        const auto* table=reinterpret_cast<const u8*>(address);
        const u32 length=read_le32(table+4);
        if(length<36||length>1024*1024) continue;
        zenith::power::acpi::SdtInfo table_info{};
        if(zenith::power::acpi::validate_sdt(table,length,nullptr,&table_info)!=
           zenith::power::acpi::Status::Success) continue;
        if(table_info.signature[0]=='F'&&table_info.signature[1]=='A'&&
           table_info.signature[2]=='C'&&table_info.signature[3]=='P') {
            platform_fadt_valid=zenith::power::acpi::parse_fadt(
                table,length,&platform_fadt)==zenith::power::acpi::Status::Success;
        } else if(table_info.signature[0]=='A'&&table_info.signature[1]=='P'&&
                  table_info.signature[2]=='I'&&table_info.signature[3]=='C') {
            u32 parsed_processors=0,parsed_ioapics=0;
            const auto status=zenith::power::acpi::parse_madt(
                table,length,collect_acpi_processor,collect_acpi_ioapic,
                &platform_processor_count,&parsed_processors,&parsed_ioapics);
            if(status==zenith::power::acpi::Status::Success) madt_found=true;
        }
    }
    if(!madt_found||!platform_fadt_valid) return false;
    platform_s5_valid=false;
    if(platform_fadt.dsdt_address&&platform_fadt.dsdt_address<0x100000000ULL) {
        const auto* dsdt=reinterpret_cast<const u8*>(platform_fadt.dsdt_address);
        const u32 dsdt_length=read_le32(dsdt+4);
        if(dsdt_length>=36&&dsdt_length<=1024U*1024U&&
           zenith::power::acpi::parse_s5_sleep_types(dsdt,dsdt_length,
               &platform_s5_type_a,&platform_s5_type_b)==zenith::power::acpi::Status::Success)
            platform_s5_valid=true;
    }
    u32 eax=1,ebx=0,ecx=0,edx=0;
    asm volatile("cpuid":"+a"(eax),"=b"(ebx),"=c"(ecx),"=d"(edx));
    const u32 bsp_apic_id=ebx>>24;
    if(!zenith::smp::initialize()) return false;
    bool bsp_added=false;
    for(u32 i=0;i<platform_processor_count;++i) {
        const auto& cpu=platform_processors[i];
        if(cpu.apic_id==bsp_apic_id) {
            if(!zenith::smp::add_cpu(cpu.apic_id,cpu.acpi_uid,true,cpu.enabled)) return false;
            bsp_added=true;
            break;
        }
    }
    if(!bsp_added&&!zenith::smp::add_cpu(bsp_apic_id,bsp_apic_id,true,true)) return false;
    for(u32 i=0;i<platform_processor_count;++i) {
        const auto& cpu=platform_processors[i];
        if(cpu.apic_id==bsp_apic_id) continue;
        if(!zenith::smp::add_cpu(cpu.apic_id,cpu.acpi_uid,false,cpu.enabled)) return false;
    }
    return zenith::smp::validate()&&zenith::smp::online_count()==1;
}


extern "C" u8 ap_trampoline_start[];
extern "C" u8 ap_trampoline_end[];
extern "C" u8 ap_trampoline_gdt_ptr[];
extern "C" u8 ap_trampoline_gdt[];
extern "C" u8 ap_trampoline_cr3[];
extern "C" u8 ap_trampoline_stack[];
extern "C" u8 ap_trampoline_entry[];
extern "C" u8 ap_trampoline_apic_id[];
extern "C" void zenith_interrupts_load_idt();
extern "C" bool zenith_arch_initialize_cpu_tss(u64 stack_top);
alignas(16) u8 ap_kernel_stacks[zenith::smp::kMaximumCpus][16*1024]{};
volatile u32 ap_online_flags[zenith::smp::kMaximumCpus]{};
extern "C" [[noreturn]] void zenith_smp_ap_entry(u32 apic_id) {
    if(!zenith::arch::x86_64::apic::initialize_local_cpu(apic_id))
        zenith::arch::x86_64::halt_forever();
    u64 bootstrap_stack_top=0;
    for(u32 i=0;i<platform_processor_count;++i)
        if(platform_processors[i].apic_id==apic_id) {
            bootstrap_stack_top=reinterpret_cast<u64>(&ap_kernel_stacks[i][sizeof(ap_kernel_stacks[i])]);
            break;
        }
    if(!bootstrap_stack_top||!zenith_arch_initialize_cpu_tss(bootstrap_stack_top))
        zenith::arch::x86_64::halt_forever();
    zenith_interrupts_load_idt();
    if(!zenith::arch::x86_64::apic::initialize_local_timer())
        zenith::arch::x86_64::halt_forever();
    for(u32 i=0;i<platform_processor_count;++i) {
        if(platform_processors[i].apic_id==apic_id) {
            (void)zenith::smp::set_state(apic_id,zenith::smp::CpuState::Online);
            __atomic_store_n(&ap_online_flags[i],1U,__ATOMIC_RELEASE);
            break;
        }
    }
    zenith::arch::x86_64::enable_interrupts();
    for(;;) asm volatile("hlt" ::: "memory");
}
bool start_application_processors() {
    if(!zenith::arch::x86_64::apic::ready()) return false;
    const u64 trampoline_size=static_cast<u64>(ap_trampoline_end-ap_trampoline_start);
    constexpr u64 trampoline_physical=0x8000;
    if(!trampoline_size||trampoline_size>4096||
       reinterpret_cast<u64>(ap_trampoline_start)==0) return false;
    if(!zenith::mm::virtual_memory::map_kernel_identity_page(trampoline_physical))
        return false;
    auto* destination=reinterpret_cast<u8*>(trampoline_physical);
    for(u64 i=0;i<4096;++i) destination[i]=0;
    for(u64 i=0;i<trampoline_size;++i) destination[i]=ap_trampoline_start[i];
    const auto offset=[](const u8* symbol)->u64 {
        return static_cast<u64>(symbol-ap_trampoline_start);
    };
    auto* gdt_pointer=reinterpret_cast<u8*>(trampoline_physical+offset(ap_trampoline_gdt_ptr));
    const u64 gdt_address=trampoline_physical+offset(ap_trampoline_gdt);
    gdt_pointer[2]=static_cast<u8>(gdt_address);
    gdt_pointer[3]=static_cast<u8>(gdt_address>>8);
    gdt_pointer[4]=static_cast<u8>(gdt_address>>16);
    gdt_pointer[5]=static_cast<u8>(gdt_address>>24);
    const u64 cr3=zenith::arch::x86_64::read_cr3()&0x000FFFFFFFFFF000ULL;
    if(cr3>0xFFFFFFFFULL) return false;
    auto* cr3_field=reinterpret_cast<volatile u32*>(trampoline_physical+offset(ap_trampoline_cr3));
    *cr3_field=static_cast<u32>(cr3);
    auto* entry_field=reinterpret_cast<volatile u64*>(trampoline_physical+offset(ap_trampoline_entry));
    *entry_field=reinterpret_cast<u64>(&zenith_smp_ap_entry);
    for(u32 i=0;i<platform_processor_count;++i) {
        const auto& cpu=platform_processors[i];
        if(!cpu.enabled) continue;
        zenith::smp::CpuInfo state{};
        if(!zenith::smp::get_cpu(cpu.apic_id,&state)||state.bootstrap) continue;
        if(cpu.apic_id>255) {
            (void)zenith::smp::set_state(cpu.apic_id,zenith::smp::CpuState::Offline);
            continue;
        }
        if(!zenith::smp::set_state(cpu.apic_id,zenith::smp::CpuState::Starting)) continue;
        auto* stack_field=reinterpret_cast<volatile u64*>(trampoline_physical+offset(ap_trampoline_stack));
        *stack_field=reinterpret_cast<u64>(&ap_kernel_stacks[i][sizeof(ap_kernel_stacks[i])]);
        auto* id_field=reinterpret_cast<volatile u32*>(trampoline_physical+offset(ap_trampoline_apic_id));
        *id_field=cpu.apic_id;
        __atomic_store_n(&ap_online_flags[i],0U,__ATOMIC_RELEASE);
        asm volatile("mfence" ::: "memory");
        if(!zenith::arch::x86_64::apic::send_init_assert(cpu.apic_id)) {
            (void)zenith::smp::set_state(cpu.apic_id,zenith::smp::CpuState::Failed);
            continue;
        }
        for(u32 delay=0;delay<10000000;++delay) asm volatile("pause");
        (void)zenith::arch::x86_64::apic::send_init_deassert(cpu.apic_id);
        for(u32 delay=0;delay<200000;++delay) asm volatile("pause");
        bool started=zenith::arch::x86_64::apic::send_startup(cpu.apic_id,8);
        for(u32 delay=0;delay<200000;++delay) asm volatile("pause");
        if(started) started=zenith::arch::x86_64::apic::send_startup(cpu.apic_id,8);
        bool online=false;
        for(u32 attempt=0;attempt<10000000;++attempt) {
            if(__atomic_load_n(&ap_online_flags[i],__ATOMIC_ACQUIRE)) {
                online=true; break;
            }
            asm volatile("pause");
        }
        if(!online) {
            (void)zenith::smp::set_state(cpu.apic_id,zenith::smp::CpuState::Failed);
            continue;
        }
        if(!zenith::arch::x86_64::apic::register_online_cpu(cpu.apic_id)) return false;
        const u64 ipi_before=zenith::arch::x86_64::apic::ipi_count();
        if(!zenith::arch::x86_64::apic::send_ipi(cpu.apic_id,0xF1)) return false;
        bool ipi_received=false;
        for(u32 attempt=0;attempt<1000000;++attempt) {
            if(zenith::arch::x86_64::apic::ipi_count()>ipi_before) {
                ipi_received=true; break;
            }
            asm volatile("pause");
        }
        if(!ipi_received) return false;
        bool local_timer_received=false;
        for(u32 attempt=0;attempt<1000000;++attempt) {
            if(zenith::arch::x86_64::apic::local_timer_ticks(cpu.apic_id)>0) {
                local_timer_received=true;
                break;
            }
            asm volatile("pause");
        }
        if(!local_timer_received) return false;
        debugcon_write("ZENITH_SMP_AP_REMOTE_IPI_PASS\\n");
        debugcon_write("ZENITH_SMP_AP_TIMER_PASS\\n");
        debugcon_write("ZENITH_SMP_AP_ONLINE\\n");
    }
    return zenith::smp::validate();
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


bool register_pci_device(void*, const zenith::arch::x86_64::pci::DeviceInfo& info) {
    using namespace zenith::drivers;
    if (info.class_code == 0x0C && info.subclass == 0x03) {
        const char hex[] = "0123456789ABCDEF";
        debugcon_write("ZENITH_USB_BARS ");
        for (u8 i = 0; i < info.bar_count; ++i) {
            const auto& bar = info.bars[i];
            debugcon_write(bar.valid ? 'V' : '-');
            debugcon_write(bar.io_space ? 'I' : 'M');
            for (int shift = 60; shift >= 0; shift -= 4)
                debugcon_write(hex[(bar.base >> shift) & 0xF]);
            debugcon_write(' ');
        }
        debugcon_write('\n');
    }
    if (info.class_code == 0x0C) {
        debugcon_write("ZENITH_USB_PCI ");
        const char hex[] = "0123456789ABCDEF";
        const u32 fields[] = {info.vendor_id, info.device_id, info.class_code, info.subclass, info.programming_interface};
        for (u32 field = 0; field < 5; ++field) {
            for (int shift = 12; shift >= 0; shift -= 4)
                debugcon_write(hex[(fields[field] >> shift) & 0xF]);
            debugcon_write(' ');
        }
        debugcon_write('\n');
    }
    if (info.class_code == 0x0C && info.subclass == 0x03 && info.programming_interface == 0x30)
        debugcon_write("ZENITH_XHCI_PCI_DEVICE\\n");
    Device device{};
    device.name = "pci-device";
    device.bus = BusType::Pci;
    device.bus_number = info.bus;
    device.slot = info.slot;
    device.function = info.function;
    device.vendor_id = info.vendor_id;
    device.device_id = info.device_id;
    device.class_code = info.class_code;
    device.subclass = info.subclass;
    device.programming_interface = info.programming_interface;
    device.revision = info.revision;
    for (u8 i = 0; i < info.bar_count && device.resource_count < kMaximumResources; ++i) {
        const auto& bar = info.bars[i];
        if (!bar.valid || !bar.base) continue;
        auto& resource = device.resources[device.resource_count++];
        resource.type = bar.io_space ? ResourceType::IoPort : ResourceType::Mmio;
        resource.base = bar.base;
        resource.length = 0;
        resource.prefetchable = bar.prefetchable;
    }
    if(info.interrupt_pin&&info.interrupt_line<16&&device.resource_count<kMaximumResources) {
        auto& interrupt=device.resources[device.resource_count++];
        interrupt.type=ResourceType::Interrupt;
        interrupt.base=info.interrupt_line;
        interrupt.length=1;
        interrupt.prefetchable=false;
    }
    return zenith::abi::succeeded(register_device(device));
}


zenith::io::Status serial_io_read(void*, u32, void* buffer, u64 size, u64* transferred) {
    if (!buffer || !transferred) return zenith::io::Status::InvalidArgument;
    *transferred = 0;
    auto* output = static_cast<char*>(buffer);
    while (*transferred < size) {
        char value = 0;
        if (!zenith::drivers::serial::read(&value)) break;
        output[(*transferred)++] = value;
    }
    return *transferred ? zenith::io::Status::Success : zenith::io::Status::WouldBlock;
}
zenith::io::Status serial_io_write(void*, u32, const void* buffer, u64 size, u64* transferred) {
    if (!buffer || !transferred) return zenith::io::Status::InvalidArgument;
    if (!zenith::drivers::serial::ready()) return zenith::io::Status::DeviceError;
    const auto* input = static_cast<const char*>(buffer);
    *transferred = 0;
    for (u64 i = 0; i < size; ++i) {
        zenith::drivers::serial::write(input[i]);
        ++*transferred;
    }
    return zenith::io::Status::Success;
}
zenith::io::Status serial_io_poll(void*, u32 requested, u32* ready) {
    if (!ready) return zenith::io::Status::InvalidArgument;
    *ready = 0;
    if ((requested & zenith::io::Readable) && zenith::drivers::serial::receive_ready())
        *ready |= zenith::io::Readable;
    if ((requested & zenith::io::Writable) && zenith::drivers::serial::ready())
        *ready |= zenith::io::Writable;
    return zenith::io::Status::Success;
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
void tcp_echo_handler(u16 local_port,u32 remote_ipv4,u16 remote_port,
                      const u8* payload,u16 payload_size,void*) {
    (void)zenith::network::interface::send_tcp(
        local_port,remote_ipv4,remote_port,payload,payload_size);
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

    auto identity_resolver = [](u64 physical_address) -> void* {
        if (physical_address >= 0x100000000ULL) return nullptr;
        return reinterpret_cast<void*>(physical_address);
    };
    if (!zenith::mm::virtual_memory::initialize(
            zenith::arch::x86_64::read_cr3(), identity_resolver)) {
        panic("VMM_INITIALIZATION_FAILED");
    }

    using zenith::mm::virtual_memory::AddressSpace;
    using zenith::mm::virtual_memory::PagePermissions;
    AddressSpace vmm_test_space{};
    if (!zenith::mm::virtual_memory::create_address_space(&vmm_test_space))
        panic("VMM_ADDRESS_SPACE_CREATE_FAILED");
    const u64 vmm_test_frame = zenith::mm::physical::allocate_frame();
    constexpr u64 vmm_test_address = 0x0000008000000000ULL;
    if (!vmm_test_frame ||
        !zenith::mm::virtual_memory::map_page(
            vmm_test_space, vmm_test_address, vmm_test_frame,
            PagePermissions{true, true, false})) {
        panic("VMM_MAP_FAILED");
    }
    u64 vmm_translation = 0;
    PagePermissions vmm_permissions{};
    if (!zenith::mm::virtual_memory::translate(
            vmm_test_space, vmm_test_address, &vmm_translation, &vmm_permissions) ||
        vmm_translation != vmm_test_frame ||
        !vmm_permissions.user || !vmm_permissions.writable ||
        vmm_permissions.executable) {
        panic("VMM_TRANSLATION_FAILED");
    }
    if (!zenith::mm::virtual_memory::protect_page(
            vmm_test_space, vmm_test_address,
            PagePermissions{false, true, false})) {
        panic("VMM_PROTECTION_FAILED");
    }
    if (!zenith::mm::virtual_memory::activate_address_space(vmm_test_space))
        panic("VMM_ACTIVATE_FAILED");
    if (!zenith::mm::virtual_memory::activate_address_space(
            zenith::mm::virtual_memory::kernel_address_space())) {
        panic("VMM_RESTORE_KERNEL_SPACE_FAILED");
    }
    u64 unmapped_frame = 0;
    if (!zenith::mm::virtual_memory::unmap_page(
            vmm_test_space, vmm_test_address, &unmapped_frame) ||
        unmapped_frame != vmm_test_frame) {
        panic("VMM_UNMAP_FAILED");
    }
    if (!zenith::mm::physical::free_frame(vmm_test_frame) ||
        !zenith::mm::virtual_memory::destroy_address_space(&vmm_test_space)) {
        panic("VMM_CLEANUP_FAILED");
    }
    debugcon_write("ZENITH_VMM_READY\n");
    debugcon_write("ZENITH_VMM_SELF_TEST_PASS\n");
    if (!initialize_acpi_and_smp(boot)) panic("ACPI_SMP_DISCOVERY_FAILED");
    debugcon_write("ZENITH_ACPI_FADT_PASS\\n");
    debugcon_write("ZENITH_ACPI_MADT_PASS\\n");
    debugcon_write("ZENITH_SMP_TOPOLOGY_PASS\\n");
    if (platform_processor_count >= 2)
        debugcon_write("ZENITH_SMP_MULTICORE_DISCOVERED\\n");
    if (zenith::smp::online_count() < platform_processor_count)
        debugcon_write("ZENITH_SMP_AP_STARTUP_PENDING\\n");
    if (platform_s5_valid) debugcon_write("ZENITH_ACPI_S5_READY\\n");

    using zenith::mm::heap::allocate;
    using zenith::mm::heap::allocate_zeroed;
    using zenith::mm::heap::deallocate;
    using zenith::mm::heap::reallocate;
    if (!zenith::mm::heap::initialize()) panic("HEAP_INITIALIZATION_FAILED");
    auto* heap_probe = static_cast<zenith::u8*>(allocate(128, 64));
    auto* heap_zeroed = static_cast<zenith::u8*>(allocate_zeroed(16, 8));
    if (!heap_probe || !heap_zeroed ||
        (reinterpret_cast<u64>(heap_probe) & 63ULL) != 0) {
        panic("HEAP_ALLOCATION_FAILED");
    }
    for (u64 i = 0; i < 128; ++i) heap_probe[i] = 0x5A;
    for (u64 i = 0; i < 128; ++i)
        if (heap_zeroed[i] != 0) panic("HEAP_ZEROED_ALLOCATION_FAILED");
    auto* heap_grown = static_cast<zenith::u8*>(reallocate(heap_probe, 256));
    if (!heap_grown) panic("HEAP_REALLOCATION_FAILED");
    for (u64 i = 0; i < 128; ++i)
        if (heap_grown[i] != 0x5A) panic("HEAP_REALLOCATION_CONTENT_FAILED");
    if (!deallocate(heap_grown) || !deallocate(heap_zeroed) ||
        !zenith::mm::heap::validate()) {
        panic("HEAP_INTEGRITY_FAILED");
    }
    const auto heap_stats = zenith::mm::heap::statistics();
    if (heap_stats.allocation_count != 0 || heap_stats.used_bytes != 0)
        panic("HEAP_ACCOUNTING_FAILED");
    debugcon_write("ZENITH_HEAP_READY\n");
    debugcon_write("ZENITH_HEAP_SELF_TEST_PASS\n");

    if (!zenith::security::initialize() || !zenith::security::validate())
        panic("SECURITY_INITIALIZATION_FAILED");
    const zenith::security::SecurityDescriptor boot_policy{
        zenith::security::kKernelPrincipal, 0,
        zenith::security::Read | zenith::security::Write | zenith::security::Control,
        0, 0, 0
    };
    if (!zenith::security::check_access(zenith::security::kKernelPrincipal,
            boot_policy, zenith::security::Read | zenith::security::Write))
        panic("SECURITY_POLICY_SELF_TEST_FAILED");
    debugcon_write("ZENITH_SECURITY_READY\\n");
    debugcon_write("ZENITH_SECURITY_SELF_TEST_PASS\\n");

    if (!zenith::syscall::initialize()) panic("SYSCALL_INITIALIZATION_FAILED");
    auto framebuffer_resolver = [](u64 physical_address) -> void* {
        if (physical_address >= 0x100000000ULL) return nullptr;
        return reinterpret_cast<void*>(physical_address);
    };
    if (zenith::graphics::framebuffer::initialize(boot->framebuffer, framebuffer_resolver))
        debugcon_write("ZENITH_FRAMEBUFFER_READY\n");
    else
        debugcon_write("ZENITH_FRAMEBUFFER_UNAVAILABLE\n");
    debugcon_write("ZENITH_SYSCALL_READY\n");
    zenith::arch::x86_64::zenith_interrupts_initialize();
    debugcon_write("ZENITH_IDT_PIC_PIT_READY\n");
    if (zenith::arch::x86_64::zenith_interrupt_self_test() != 0) panic("INTERRUPT_SELF_TEST_FAILED");
    debugcon_write("ZENITH_INTERRUPT_TEST_PASS\n");
    if (!zenith::arch::x86_64::apic::initialize()) panic("LOCAL_APIC_INITIALIZATION_FAILED");
    if (!zenith_arch_initialize_cpu_tss(0)) panic("BSP_TSS_INITIALIZATION_FAILED");
    if (!zenith::arch::x86_64::apic::self_test()) panic("LOCAL_APIC_SELF_TEST_FAILED");
    debugcon_write("ZENITH_LOCAL_APIC_READY\\n");
    debugcon_write("ZENITH_LOCAL_APIC_IPI_TEST_PASS\\n");
    if (!zenith::arch::x86_64::apic::initialize_timer(100))
        panic("LOCAL_APIC_TIMER_INITIALIZATION_FAILED");
    debugcon_write("ZENITH_LOCAL_APIC_TIMER_READY\\n");
    if (platform_processor_count > 1) {
        if (!start_application_processors()) panic("SMP_AP_STARTUP_FAILED");
        u32 expected_online=0;
        for(u32 i=0;i<platform_processor_count;++i)
            if(platform_processors[i].enabled&&platform_processors[i].apic_id<=255) ++expected_online;
        if (zenith::smp::online_count() != expected_online)
            panic("SMP_AP_ONLINE_COUNT_MISMATCH");
        debugcon_write("ZENITH_SMP_AP_STARTUP_PASS\\n");
    }

    if (!zenith::drivers::initialize()) panic("ZDF_INITIALIZATION_FAILED");
    if (!zenith::abi::succeeded(
            zenith::drivers::register_driver(zenith::drivers::serial::driver()))) {
        panic("UART_DRIVER_REGISTRATION_FAILED");
    }
    zenith::drivers::Device serial_device{};
    serial_device.name = "COM1";
    serial_device.bus = zenith::drivers::BusType::Platform;
    serial_device.vendor_id = 0xFFFF;
    serial_device.device_id = 0x03F8;
    serial_device.resource_count = 1;
    serial_device.resources[0] = {
        zenith::drivers::ResourceType::IoPort, 0x3F8, 8, false
    };
    if (!zenith::abi::succeeded(zenith::drivers::register_device(serial_device)) ||
        !zenith::drivers::serial::ready()) {
        panic("UART_INITIALIZATION_FAILED");
    }
    zenith::drivers::serial::write("ZENITH_UART_16550_READY\r\n");
    debugcon_write("ZENITH_UART_READY\n");
    if (!zenith::io::initialize()) panic("IO_INITIALIZATION_FAILED");
    const zenith::io::Device serial_io_device{
        "serial0", nullptr,
        {serial_io_read, serial_io_write, nullptr, serial_io_poll},
        zenith::io::CanRead | zenith::io::CanWrite | zenith::io::CanPoll
    };
    if (zenith::io::register_device(serial_io_device) != zenith::io::Status::Success)
        panic("IO_DEVICE_REGISTRATION_FAILED");
    zenith::io::Handle serial_io_handle = 0;
    if (zenith::io::open("serial0", zenith::io::Read | zenith::io::Write | zenith::io::NonBlocking,
                         &serial_io_handle) != zenith::io::Status::Success)
        panic("IO_OPEN_FAILED");
    constexpr char io_message[] = "ZenithOS: generic I/O online\r\n";
    const auto io_write = zenith::io::write(serial_io_handle, io_message, sizeof(io_message) - 1);
    if (io_write.status != zenith::io::Status::Success ||
        io_write.transferred != sizeof(io_message) - 1)
        panic("IO_WRITE_FAILED");
    u32 io_ready = 0;
    if (zenith::io::poll(serial_io_handle, zenith::io::Writable, &io_ready) != zenith::io::Status::Success ||
        !(io_ready & zenith::io::Writable)) panic("IO_POLL_FAILED");
    char io_input = 0;
    if (zenith::io::read(serial_io_handle, &io_input, 1).status != zenith::io::Status::WouldBlock)
        panic("IO_NONBLOCKING_READ_FAILED");
    if (zenith::io::close(serial_io_handle) != zenith::io::Status::Success ||
        !zenith::io::validate()) panic("IO_INVARIANT_FAILED");
    const auto io_stats = zenith::io::statistics();
    if (io_stats.devices != 1 || io_stats.open_handles != 0 ||
        io_stats.bytes_written != sizeof(io_message) - 1)
        panic("IO_ACCOUNTING_FAILED");
    debugcon_write("ZENITH_IO_READY\n");
    debugcon_write("ZENITH_IO_SELF_TEST_PASS\n");

    if (!zenith::abi::succeeded(
            zenith::drivers::register_driver(zenith::drivers::network::e1000::driver()))) {
        panic("E1000_DRIVER_REGISTRATION_FAILED");
    }
    if (!zenith::abi::succeeded(
            zenith::drivers::register_driver(zenith::drivers::usb::xhci::driver()))) {
        panic("XHCI_DRIVER_REGISTRATION_FAILED");
    }
    if (!zenith::abi::succeeded(
            zenith::drivers::register_driver(zenith::drivers::audio::ac97::driver()))) {
        panic("AC97_DRIVER_REGISTRATION_FAILED");
    }
    zenith::arch::x86_64::pci::ConfigAccess pci_access{
        [](void*, u8 bus, u8 slot, u8 function, u16 offset) -> u32 {
            return zenith::arch::x86_64::pci::read_config32(bus, slot, function, offset);
        }, nullptr
    };
    const auto pci_result = zenith::arch::x86_64::pci::enumerate(
        pci_access, register_pci_device, nullptr, zenith::drivers::kMaximumDevices);
    if (pci_result.discovered == 0 || pci_result.delivered == 0)
        panic("PCI_ENUMERATION_FAILED");
    if (!zenith::drivers::network::e1000::ready()) panic("E1000_INITIALIZATION_FAILED");
    if (!zenith::drivers::usb::xhci::ready()) panic("XHCI_INITIALIZATION_FAILED");
    zenith::storage::BlockDevice usb_storage{};
    if (!zenith::drivers::usb::xhci::block_device(&usb_storage))
        panic("USB_MASS_STORAGE_BLOCK_DEVICE_MISSING");
    platform_usb_storage=usb_storage;
    platform_usb_storage_valid=true;
    debugcon_write("ZENITH_USB_BLOCK_DEVICE_READY\\n");
    u8 usb_boot_sector[512]{};
    if (zenith::storage::read_blocks(usb_storage,0,1,usb_boot_sector)!=zenith::storage::BlockStatus::Success)
        panic("USB_MASS_STORAGE_BLOCK_READ_FAILED");
    if (usb_boot_sector[510]!=0x55||usb_boot_sector[511]!=0xAA)
        panic("USB_MASS_STORAGE_BOOT_SECTOR_INVALID");
    debugcon_write("ZENITH_USB_BLOCK_READ_PASS\\n");
    if (zenith::storage::flush(usb_storage)!=zenith::storage::BlockStatus::Success)
        panic("USB_MASS_STORAGE_FLUSH_FAILED");
    debugcon_write("ZENITH_USB_BLOCK_FLUSH_PASS\\n");

    debugcon_write("ZENITH_XHCI_READY\\n");
    if (zenith::drivers::audio::ac97::ready()) {
        debugcon_write("ZENITH_AC97_READY\\n");
        alignas(16) zenith::i16 audio_test_samples[2048]{};
        for (u32 frame=0;frame<1024;++frame) {
            const zenith::i16 sample=(frame%96U)<48U?7000:-7000;
            audio_test_samples[frame*2]=sample;
            audio_test_samples[frame*2+1]=sample;
        }
        if (zenith::drivers::audio::ac97::write_samples(audio_test_samples,1024)!=1024)
            panic("AC97_PCM_QUEUE_FAILED");
        debugcon_write("ZENITH_AC97_PCM_QUEUE_READY\\n");
    }
    debugcon_write("ZENITH_E1000_READY\\n");
    if (!zenith::network::interface::initialize(0x0A00020FU))
        panic("NETWORK_INTERFACE_INITIALIZATION_FAILED");
    debugcon_write("ZENITH_NETWORK_INTERFACE_READY\\n");
    if (zenith::network::interface::listen_tcp(4242,tcp_echo_handler,nullptr) !=
        zenith::network::interface::Status::Success)
        panic("TCP_ECHO_LISTENER_INITIALIZATION_FAILED");
    debugcon_write("ZENITH_TCP_LISTENER_READY\\n");
    if (zenith::network::interface::dhcp_start() != zenith::network::interface::Status::Success)
        debugcon_write("ZENITH_DHCP_DISCOVER_FAILED\\n");
    else
        debugcon_write("ZENITH_DHCP_DISCOVER_SENT\\n");
    if (!zenith::drivers::validate()) panic("ZDF_INVARIANT_FAILED");
    debugcon_write("ZENITH_ZDF_READY\n");
    debugcon_write("ZENITH_PCI_ENUMERATION_PASS\n");
    zenith::drivers::serial::write("ZenithOS: PCI devices discovered\r\n");
    debugcon_write("ZENITH_DRIVER_FRAMEWORK_PASS\n");

    zenith::storage::BlockDevice filesystem_device{
        filesystem_ramdisk, kFilesystemRamdiskSectors, 512,
        ramdisk_read, ramdisk_write, ramdisk_flush
    };
    if (!zenith::filesystem::vfs::initialize() ||
        zenith::filesystem::zenithfs::format(filesystem_device) !=
            zenith::filesystem::vfs::Status::Success ||
        zenith::filesystem::zenithfs::mount(filesystem_device) !=
            zenith::filesystem::vfs::Status::Success ||
        zenith::filesystem::vfs::mount("/", zenith::filesystem::zenithfs::operations(), nullptr) !=
            zenith::filesystem::vfs::Status::Success) {
        panic("FILESYSTEM_INITIALIZATION_FAILED");
    }
    if (zenith::filesystem::vfs::create("/boot.txt") !=
        zenith::filesystem::vfs::Status::Success) panic("FILESYSTEM_CREATE_FAILED");
    zenith::filesystem::vfs::FileHandle filesystem_handle = 0;
    if (zenith::filesystem::vfs::open("/boot.txt",
            zenith::filesystem::vfs::Read | zenith::filesystem::vfs::Write,
            &filesystem_handle) != zenith::filesystem::vfs::Status::Success) {
        panic("FILESYSTEM_OPEN_FAILED");
    }
    constexpr char filesystem_message[] = "ZenithFS boot self-test";
    u64 filesystem_written = 0;
    if (zenith::filesystem::vfs::write(filesystem_handle, filesystem_message,
            sizeof(filesystem_message) - 1, &filesystem_written) !=
            zenith::filesystem::vfs::Status::Success ||
        filesystem_written != sizeof(filesystem_message) - 1) {
        panic("FILESYSTEM_WRITE_FAILED");
    }
    u64 filesystem_position = 0;
    if (zenith::filesystem::vfs::seek(filesystem_handle, 0, 0, &filesystem_position) !=
        zenith::filesystem::vfs::Status::Success) panic("FILESYSTEM_SEEK_FAILED");
    char filesystem_readback[sizeof(filesystem_message)]{};
    u64 filesystem_read = 0;
    if (zenith::filesystem::vfs::read(filesystem_handle, filesystem_readback,
            sizeof(filesystem_readback) - 1, &filesystem_read) !=
            zenith::filesystem::vfs::Status::Success ||
        filesystem_read != sizeof(filesystem_message) - 1) {
        panic("FILESYSTEM_READ_FAILED");
    }
    for (u64 i = 0; i < filesystem_read; ++i)
        if (filesystem_readback[i] != filesystem_message[i]) panic("FILESYSTEM_DATA_MISMATCH");
    if (zenith::filesystem::vfs::close(filesystem_handle) !=
            zenith::filesystem::vfs::Status::Success ||
        !zenith::filesystem::vfs::validate() ||
        !zenith::filesystem::zenithfs::validate()) panic("FILESYSTEM_INVARIANT_FAILED");
    if (zenith::filesystem::vfs::unmount("/") != zenith::filesystem::vfs::Status::Success)
        panic("FILESYSTEM_UNMOUNT_FAILED");
    zenith::filesystem::zenithfs::unmount();
    debugcon_write("ZENITH_VFS_READY\n");
    debugcon_write("ZENITH_ZENITHFS_SELF_TEST_PASS\n");



    using zenith::kernel::scheduler::create_thread;
    using zenith::kernel::scheduler::start;
    using zenith::kernel::scheduler::yield;
    static volatile u64 worker_a_count = 0;
    static volatile u64 worker_b_count = 0;
    auto worker_a = [](void*) {
        for (u64 i = 0; i < 128; ++i) {
            worker_a_count = worker_a_count + 1;
            yield();
        }
    };
    auto worker_b = [](void*) {
        for (u64 i = 0; i < 128; ++i) {
            worker_b_count = worker_b_count + 1;
            yield();
        }
    };
    if (!zenith::kernel::scheduler::initialize()) panic("SCHEDULER_INITIALIZATION_FAILED");
    const u64 worker_a_id = create_thread(worker_a);
    const u64 worker_b_id = create_thread(worker_b);
    if (!worker_a_id || !worker_b_id || worker_a_id == worker_b_id)
        panic("SCHEDULER_THREAD_CREATION_FAILED");

    zenith::kernel::synchronization::Spinlock scheduler_test_lock;
    const u64 lock_flags = scheduler_test_lock.lock();
    if (!scheduler_test_lock.is_locked()) panic("SPINLOCK_ACQUIRE_FAILED");
    scheduler_test_lock.unlock(lock_flags);
    if (scheduler_test_lock.is_locked()) panic("SPINLOCK_RELEASE_FAILED");

    debugcon_write("ZENITH_SCHEDULER_READY\n");
    if (!start()) panic("SCHEDULER_START_FAILED");
    if (worker_a_count != 128 || worker_b_count != 128 ||
        zenith::kernel::scheduler::completed_threads() != 2) {
        panic("SCHEDULER_SELF_TEST_FAILED");
    }
    debugcon_write("ZENITH_SCHEDULER_SELF_TEST_PASS\n");
    u64 syscall_result = static_cast<u64>(zenith::syscall::Number::GetAbiVersion);
    asm volatile("int $0x80" : "+a"(syscall_result) :: "rcx", "r11", "memory");
    if (syscall_result != zenith::syscall::kAbiVersion) panic("SYSCALL_ABI_VERSION_FAILED");
    syscall_result = static_cast<u64>(zenith::syscall::Number::GetThreadId);
    asm volatile("int $0x80" : "+a"(syscall_result) :: "rcx", "r11", "memory");
    if (syscall_result != 1) panic("SYSCALL_THREAD_ID_FAILED");
    syscall_result = static_cast<u64>(zenith::syscall::Number::GetUptimeTicks);
    asm volatile("int $0x80" : "+a"(syscall_result) :: "rcx", "r11", "memory");
    if (syscall_result == 0) panic("SYSCALL_UPTIME_FAILED");
    syscall_result = static_cast<u64>(zenith::syscall::Number::Yield);
    asm volatile("int $0x80" : "+a"(syscall_result) :: "rcx", "r11", "memory");
    if (syscall_result != 0) panic("SYSCALL_YIELD_FAILED");
    debugcon_write("ZENITH_SYSCALL_SELF_TEST_PASS\\n");
    debugcon_write("ZENITH_USER_MODE_ARCH_CHECK\n");
    if (!zenith::arch::x86_64::zenith_arch_user_mode_ready()) panic("USER_MODE_ARCH_NOT_READY");
    debugcon_write("ZENITH_USER_MODE_ARCH_READY\n");
    if (!zenith::process::initialize()) panic("PROCESS_INITIALIZATION_FAILED");
    debugcon_write("ZENITH_PROCESS_READY\n");
    alignas(4096) static u8 user_smoke_image[8192]{};
    const u64 user_smoke_size = zenith::process::test::build_smoke_elf(user_smoke_image, sizeof(user_smoke_image));
    u64 user_smoke_pid = 0;
    if (!user_smoke_size || zenith::process::create(user_smoke_image, user_smoke_size, &user_smoke_pid) != zenith::process::Status::Success)
        panic("USER_PROCESS_CREATE_FAILED");
    debugcon_write("ZENITH_USER_SMOKE_PROCESS_CREATED\n");
    if (!zenith::process::validate()) panic("PROCESS_INVARIANT_FAILED");
#ifdef ZENITH_HAS_NML_DEMO
    const u64 nml_demo_image_size =
        reinterpret_cast<u64>(zenith_nml_demo_end) -
        reinterpret_cast<u64>(zenith_nml_demo_start);
    u64 nml_demo_pid = 0;
    if (!nml_demo_image_size ||
        zenith::process::create(zenith_nml_demo_start, nml_demo_image_size, &nml_demo_pid) !=
            zenith::process::Status::Success)
        panic("NML_DEMO_PROCESS_CREATE_FAILED");
    debugcon_write("ZENITH_NML_DEMO_PROCESS_CREATED\n");
    if (zenith::input::events::set_focus(nml_demo_pid) !=
        zenith::input::events::Status::Success)
        panic("NML_DEMO_INPUT_FOCUS_FAILED");
    debugcon_write("ZENITH_NML_DEMO_FOCUS_READY\n");
    const auto nml_demo_graphics_before = zenith::graphics::framebuffer::statistics();
    debugcon_write("ZENITH_NML_DEMO_READY\\n");
#endif
    zenith::process::Info initial_user_info{};
    zenith::security::Principal initial_user_principal{};
    if (!zenith::process::get_info(user_smoke_pid, &initial_user_info) ||
        !zenith::security::get_principal(initial_user_info.principal_id, &initial_user_principal) ||
        initial_user_principal.privilege != zenith::security::PrivilegeLevel::User ||
        initial_user_principal.capabilities != 0)
        panic("USER_PRINCIPAL_ASSOCIATION_FAILED");
    debugcon_write("ZENITH_USERMODE_READY\n");
    if (!start()) panic("USER_PROCESS_SCHEDULER_FAILED");
#ifdef ZENITH_HAS_NML_DEMO
    zenith::process::Info nml_demo_info{};
    if (!zenith::process::get_info(nml_demo_pid, &nml_demo_info))
        panic("NML_DEMO_INFO_UNAVAILABLE");
    if (nml_demo_info.state != zenith::process::State::Exited ||
        nml_demo_info.exit_code != 0) {
        debugcon_write("ZENITH_NML_DEMO_STATE=");
        debugcon_write_u64(static_cast<u64>(nml_demo_info.state));
        debugcon_write("\nZENITH_NML_DEMO_EXIT_CODE=");
        debugcon_write_u64(static_cast<u64>(nml_demo_info.exit_code));
        debugcon_write("\n");
        panic("NML_DEMO_EXECUTION_FAILED");
    }
    const auto nml_demo_graphics_after = zenith::graphics::framebuffer::statistics();
    debugcon_write("ZENITH_NML_FRAMES=");
    debugcon_write_u64(nml_demo_graphics_after.frames);
    debugcon_write("\nZENITH_NML_PIXELS=");
    debugcon_write_u64(nml_demo_graphics_after.pixels);
    debugcon_write("\n");
    if (nml_demo_graphics_after.frames < nml_demo_graphics_before.frames + 1 ||
        nml_demo_graphics_after.pixels <= nml_demo_graphics_before.pixels)
        panic("NML_DEMO_FRAME_PRESENTATION_FAILED");
    debugcon_write("ZENITH_NML_DEMO_OK\\n");
    debugcon_write("ZENITH_LOGIN_SCREEN_READY\\n");
#endif
    zenith::process::Info user_smoke_info{};
    if (!zenith::process::get_info(user_smoke_pid, &user_smoke_info) ||
        user_smoke_info.state != zenith::process::State::Exited || user_smoke_info.exit_code != 0)
        panic("USER_PROCESS_EXECUTION_FAILED");
    if (!zenith::process::reap_terminated() || !zenith::process::validate() ||
        !zenith::process::get_info(user_smoke_pid, &user_smoke_info) ||
        user_smoke_info.state != zenith::process::State::Reaped)
        panic("USER_PROCESS_REAP_FAILED");
    // A second user process deliberately executes UD2. The kernel must reap
    // the faulting process without panicking or corrupting the kernel context.
    user_smoke_image[4096] = 0x0F;
    user_smoke_image[4097] = 0x0B;
    u64 faulting_pid = 0;
    if (zenith::process::create(user_smoke_image, user_smoke_size, &faulting_pid) != zenith::process::Status::Success)
        panic("USER_FAULT_PROCESS_CREATE_FAILED");
    if (!start()) panic("USER_FAULT_SCHEDULER_FAILED");
    zenith::process::Info faulting_info{};
    if (!zenith::process::get_info(faulting_pid, &faulting_info) ||
        faulting_info.state != zenith::process::State::Faulted ||
        faulting_info.fault_vector != 6)
        panic("USER_FAULT_ISOLATION_FAILED");
    if (!zenith::process::reap_terminated() || !zenith::process::validate())
        panic("USER_FAULT_REAP_FAILED");
    debugcon_write("ZENITH_USERMODE_SELF_TEST_PASS\n");

    debugcon_write("ZENITH_KERNEL_ENTRY_READY\n");

    // Zeus bootstrap terminal: serial-backed command interface. It is kept
    // kernel-resident until user-pointer copyin/copyout and process file
    // descriptors are implemented; never expose arbitrary user buffers here.
    debugcon_write("ZENITH_SHELL_READY\n");
    zenith::drivers::serial::write("\r\nZenithOS Zeus 1.0\r\n");
    zenith::drivers::serial::write("Digite 'help' para listar os comandos.\r\n");
    u64 session_id = 1;
    char command_line[128]{};
    u32 command_length = 0;
    bool dhcp_bound_logged = false;
    bool audio_progress_logged = false;
bool audio_queue_logged = false;
    for (;;) {
        zenith::drivers::serial::write("zeus[");
        char digits[21]{};
        u32 digit_count = 0;
        u64 value = session_id;
        do { digits[digit_count++] = static_cast<char>('0' + (value % 10)); value /= 10; } while (value && digit_count < 20);
        while (digit_count) zenith::drivers::serial::write(digits[--digit_count]);
        zenith::drivers::serial::write("]$ ");
        command_length = 0;
        for (;;) {
            u32 network_processed = 0;
            (void)zenith::network::interface::poll(8, &network_processed);
            zenith::drivers::audio::ac97::poll();
            zenith::drivers::usb::xhci::poll();
            const auto audio_status = zenith::drivers::audio::ac97::information();
            if (!audio_progress_logged && audio_status.descriptors_completed > 0) {
                debugcon_write("ZENITH_AC97_DMA_PROGRESS\\n");
                audio_progress_logged = true;
            }
            if (!audio_queue_logged && audio_status.queued_batches_started > 0) {
                debugcon_write("ZENITH_AC97_PCM_BATCH_STARTED\\n");
                audio_queue_logged = true;
            }
            if (!dhcp_bound_logged &&
                zenith::network::interface::dhcp_state() == zenith::network::interface::DhcpState::Bound) {
                debugcon_write("ZENITH_DHCP_BOUND\\n");
                dhcp_bound_logged = true;
            }
            char ch = 0;
            if (!zenith::drivers::serial::read(&ch)) {
                zenith::kernel::scheduler::yield();
                continue;
            }
            if (ch == '\r' || ch == '\n') {
                zenith::drivers::serial::write("\r\n");
                break;
            }
            if (ch == 8 || ch == 127) {
                if (command_length) {
                    --command_length;
                    zenith::drivers::serial::write("\b \b");
                }
                continue;
            }
            if (ch >= 32 && ch < 127 && command_length + 1 < sizeof(command_line)) {
                command_line[command_length++] = ch;
                zenith::drivers::serial::write(ch);
            }
        }
        command_line[command_length] = 0;
        u32 begin = 0;
        while (begin < command_length && command_line[begin] == ' ') ++begin;
        u32 end = begin;
        while (end < command_length && command_line[end] != ' ') ++end;
        const u32 command_size = end - begin;
        while (end < command_length && command_line[end] == ' ') ++end;
        const char* argument = command_line + end;
        auto equals = [&](const char* expected) {
            u32 i = 0;
            while (expected[i] && i < command_size && command_line[begin + i] == expected[i]) ++i;
            return expected[i] == 0 && i == command_size;
        };
        if (!command_size) continue;
        if (equals("help")) {
            zenith::drivers::serial::write("help clear uname version uptime session logout echo status usbtest reboot shutdown exit\r\n");
        } else if (equals("clear")) {
            zenith::drivers::serial::write("\x1B[2J\x1B[H");
        } else if (equals("uname")) {
            zenith::drivers::serial::write("ZenithOS 1.0 x86_64 UEFI kernel=monolithic\r\n");
        } else if (equals("version")) {
            zenith::drivers::serial::write("ZenithOS 1.0 | C++20 + x86_64 Assembly | syscall ABI 1.1\r\n");
        } else if (equals("uptime")) {
            zenith::drivers::serial::write("PIT ticks: ");
            u64 ticks = zenith::arch::x86_64::zenith_interrupt_timer_ticks();
            char number[21]{}; u32 n = 0;
            do { number[n++] = static_cast<char>('0' + ticks % 10); ticks /= 10; } while (ticks && n < 20);
            while (n) zenith::drivers::serial::write(number[--n]);
            zenith::drivers::serial::write("\r\n");
        } else if (equals("session")) {
            zenith::drivers::serial::write("Sessao ativa: ");
            char session_digits[21]{}; u32 session_count = 0; u64 session_value = session_id;
            do { session_digits[session_count++] = static_cast<char>('0' + session_value % 10); session_value /= 10; } while (session_value && session_count < 20);
            while (session_count) zenith::drivers::serial::write(session_digits[--session_count]);
            zenith::drivers::serial::write(" | Zeus local / principal kernel\r\n");
        } else if (equals("logout")) {
            ++session_id;
            zenith::drivers::serial::write("Sessao encerrada. Nova sessao local iniciada.\r\n");
        } else if (equals("echo")) {
            zenith::drivers::serial::write(argument);
            zenith::drivers::serial::write("\r\n");
        } else if (equals("status")) {
            zenith::drivers::serial::write("Kernel: online | PMM: online | VMM: online | VFS: online | ZDF: online | scheduler: online\r\n");
        } else if (equals("usbtest")) {
            if (!platform_usb_storage_valid) {
                zenith::drivers::serial::write("USB storage indisponivel.\\r\\n");
            } else {
                alignas(4096) static u8 ring_test_buffer[32U*512U];
                bool ring_test_ok=true;
                for (u32 pass=0;pass<4;++pass) {
                    if (zenith::storage::read_blocks(platform_usb_storage,0,32,ring_test_buffer)!=
                        zenith::storage::BlockStatus::Success) {
                        ring_test_ok=false;
                        break;
                    }
                }
                if (ring_test_ok) {
                    debugcon_write("ZENITH_USB_RING_WRAP_PASS\\n");
                    zenith::drivers::serial::write("USB ring wrap OK.\\r\\n");
                } else {
                    zenith::drivers::serial::write("USB ring wrap falhou.\\r\\n");
                }
            }
        } else if (equals("reboot")) {
            if (!platform_fadt_valid) {
                zenith::drivers::serial::write("ACPI reset indisponivel.\\r\\n");
            } else {
                debugcon_write("ZENITH_REBOOT_REQUESTED\\n");
                zenith::drivers::serial::write("Solicitando reinicializacao ACPI...\\r\\n");
                if (zenith::power::acpi::execute_platform_reset(platform_fadt) !=
                    zenith::power::acpi::Status::Success)
                    zenith::drivers::serial::write("Falha ao solicitar reset ACPI.\\r\\n");
                halt();
            }
        } else if (equals("shutdown")) {
            if (!platform_fadt_valid || !platform_s5_valid) {
                zenith::drivers::serial::write("ACPI S5 indisponivel.\\r\\n");
            } else {
                debugcon_write("ZENITH_SHUTDOWN_REQUESTED\\n");
                zenith::drivers::serial::write("Solicitando desligamento ACPI S5...\\r\\n");
                if (zenith::power::acpi::execute_platform_shutdown(
                        platform_fadt,platform_s5_type_a,platform_s5_type_b) !=
                        zenith::power::acpi::Status::Success)
                    zenith::drivers::serial::write("Falha ao solicitar ACPI S5.\\r\\n");
                halt();
            }
        } else if (equals("exit")) {
            zenith::drivers::serial::write("Zeus encerrado. CPU parada.\r\n");
            halt();
        } else {
            zenith::drivers::serial::write("Comando desconhecido. Use 'help'.\r\n");
        }
    }

}
