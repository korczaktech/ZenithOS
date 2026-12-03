#include <zenith/drivers/usb/xhci.hpp>
#include <zenith/arch/x86_64/pci.hpp>
#include <zenith/mm/physical.hpp>
#include <zenith/mm/virtual.hpp>

namespace zenith::drivers::usb::xhci {
namespace {
constexpr u32 kMmioSpan = 0x10000;
constexpr u64 kMmioVirtualBase = 0xFFFFC00000000000ULL;
constexpr u32 kPageBytes = 4096;
constexpr u32 kCommandRingEntries = 256;
constexpr u32 kEventRingEntries = 256;
constexpr u32 kUsbCmd = 0x00;
constexpr u32 kUsbSts = 0x04;
constexpr u32 kPageSize = 0x08;
constexpr u32 kCrcr = 0x18;
constexpr u32 kDcbaap = 0x30;
constexpr u32 kConfig = 0x38;
constexpr u32 kCmdRun = 1U;
constexpr u32 kCmdReset = 1U << 1;
constexpr u32 kStsHalted = 1U;
constexpr u32 kStsControllerNotReady = 1U << 11;

struct __attribute__((packed, aligned(16))) Trb {
    u64 parameter;
    u32 status;
    u32 control;
};
struct __attribute__((packed)) ErstEntry {
    u64 segment_base;
    u32 segment_size;
    u32 reserved;
};
static_assert(sizeof(Trb) == 16);
static_assert(sizeof(ErstEntry) == 16);

volatile u32* mmio = nullptr;
u32 mapped_mmio_pages = 0;
volatile u32* operational = nullptr;
u64 dcbaa_physical = 0;
u64 command_ring_physical = 0;
u64 event_ring_physical = 0;
u64 erst_physical = 0;
Information info{};
bool controller_ready = false;
void debug_marker(const char* value) {
    while (*value) {
        const char c=*value++;
        asm volatile("outb %0,%1"::"a"(c),"Nd"(static_cast<u16>(0xE9)));
    }
}

u32 read32(u32 offset) { return mmio[offset / 4]; }
void write32(u32 offset,u32 value) { mmio[offset / 4] = value; (void)mmio[offset / 4]; }
u64 read64(u32 offset) {
    return *reinterpret_cast<volatile u64*>(reinterpret_cast<volatile u8*>(mmio) + offset);
}
void write64(u32 offset,u64 value) {
    *reinterpret_cast<volatile u64*>(reinterpret_cast<volatile u8*>(mmio) + offset) = value;
    (void)read64(offset);
}
bool wait_mask(u32 offset,u32 mask,u32 expected) {
    for(u32 i=0;i<10000000;++i) {
        if((read32(offset)&mask)==expected) return true;
        asm volatile("pause");
    }
    return false;
}
bool map_mmio(u64 physical_base) {
    const u64 page_base = physical_base & ~0xFFFULL;
    const u64 offset = physical_base & 0xFFFULL;
    const u64 bytes = offset + kMmioSpan;
    const u32 pages = static_cast<u32>((bytes + 0xFFFULL) / 0x1000ULL);
    if (!pages || pages > 17 || page_base > 0x000FFFFFFFFFF000ULL ||
        page_base + static_cast<u64>(pages - 1) * 0x1000ULL > 0x000FFFFFFFFFF000ULL)
        return false;
    for (u32 i = 0; i < pages; ++i) {
        if (!mm::virtual_memory::map_kernel_mmio_page(
                kMmioVirtualBase + static_cast<u64>(i) * 0x1000ULL,
                page_base + static_cast<u64>(i) * 0x1000ULL)) {
            for (u32 j = 0; j < i; ++j)
                mm::virtual_memory::unmap_kernel_mmio_page(
                    kMmioVirtualBase + static_cast<u64>(j) * 0x1000ULL);
            return false;
        }
    }
    mapped_mmio_pages = pages;
    mmio = reinterpret_cast<volatile u32*>(kMmioVirtualBase + offset);
    return true;
}
void unmap_mmio() {
    for (u32 i = 0; i < mapped_mmio_pages; ++i)
        mm::virtual_memory::unmap_kernel_mmio_page(
            kMmioVirtualBase + static_cast<u64>(i) * 0x1000ULL);
    mapped_mmio_pages = 0;
    mmio = nullptr;
    operational = nullptr;
}
void* dma_ptr(u64 physical) {
    if(!physical || physical>=0x100000000ULL) return nullptr;
    return reinterpret_cast<void*>(physical);
}
bool allocate_page(u64* physical) {
    *physical=mm::physical::allocate_frame();
    if(!*physical || *physical>=0x100000000ULL) {
        if(*physical) mm::physical::free_frame(*physical);
        *physical=0; return false;
    }
    auto* bytes=static_cast<u8*>(dma_ptr(*physical));
    if(!bytes) { mm::physical::free_frame(*physical); *physical=0; return false; }
    for(u32 i=0;i<kPageBytes;++i) bytes[i]=0;
    return true;
}
void release_dma() {
    if(dcbaa_physical) mm::physical::free_frame(dcbaa_physical);
    if(command_ring_physical) mm::physical::free_frame(command_ring_physical);
    if(event_ring_physical) mm::physical::free_frame(event_ring_physical);
    if(erst_physical) mm::physical::free_frame(erst_physical);
    dcbaa_physical=command_ring_physical=event_ring_physical=erst_physical=0;
}
bool initialize_controller(Device& device) {
    debug_marker("XHCI_PROBE_BEGIN\n");
    if(controller_ready) return false;
    u64 base=0;
    for(u8 i=0;i<device.resource_count;++i) {
        const Resource& r=device.resources[i];
        if(r.type==ResourceType::Mmio && r.base &&
           r.base <= 0x000FFFFFFFFFF000ULL && r.base + kMmioSpan > r.base) { base=r.base; break; }
    }
    if(!base) { debug_marker("XHCI_NO_MMIO_BAR\n"); return false; }
    debug_marker("XHCI_BAR_FOUND\n");
    if(!map_mmio(base)) { debug_marker("XHCI_MMIO_MAP_FAILED\\n"); return false; }

    const u32 command=arch::x86_64::pci::read_config32(device.bus_number,device.slot,device.function,4);
    if(!arch::x86_64::pci::write_config32(device.bus_number,device.slot,device.function,4,
                                          (command&0xFFFFU)|0x0006U)) {
        unmap_mmio(); return false;
    }

    debug_marker("XHCI_PCI_ENABLED\n");
    const u32 cap0=read32(0);
    const u8 cap_length=static_cast<u8>(cap0&0xFFU);
    const u16 version=static_cast<u16>(cap0>>16);
    const u32 hcs1=read32(4);
    const u32 hcs2=read32(8);
    const u32 hcc1=read32(0x10);
    const u32 doorbell_offset=read32(0x14)&~3U;
    const u32 runtime_offset=read32(0x18)&~0x1FU;
    if(cap_length<0x20 || version<0x0100 || doorbell_offset+4>kMmioSpan ||
       runtime_offset+0x40>kMmioSpan || cap_length+0x40>kMmioSpan) {
        mmio=nullptr; return false;
    }
    debug_marker("XHCI_CAPS_OK\n");
    const u32 scratchpads=((hcs2>>27)&0x1FU)<<5 | ((hcs2>>21)&0x1FU);
    if(scratchpads) { debug_marker("XHCI_SCRATCHPADS_UNSUPPORTED\n"); mmio=nullptr; return false; }
    operational=reinterpret_cast<volatile u32*>(reinterpret_cast<volatile u8*>(mmio)+cap_length);
    const u32 max_slots= hcs1&0xFFU;
    const u32 max_ports=(hcs1>>24)&0xFFU;
    if(!max_slots || !(read32(cap_length+kPageSize)&1U)) { unmap_mmio(); return false; }

    debug_marker("XHCI_PAGESIZE_OK\n");
    if((read32(cap_length+kUsbSts)&kStsHalted)==0) {
        // Stop a controller that firmware left running, then wait for halt.
        write32(cap_length+kUsbCmd,read32(cap_length+kUsbCmd)&~kCmdRun);
        if(!wait_mask(cap_length+kUsbSts,kStsHalted,kStsHalted)) {
            mmio=nullptr; operational=nullptr; return false;
        }
    }
    debug_marker("XHCI_HALTED\n");
    write32(cap_length+kUsbCmd,read32(cap_length+kUsbCmd)|kCmdReset);
    if(!wait_mask(cap_length+kUsbCmd,kCmdReset,0) ||
       !wait_mask(cap_length+kUsbSts,kStsControllerNotReady,0)) {
        mmio=nullptr; operational=nullptr; return false;
    }
    debug_marker("XHCI_RESET_OK\n");
    if(!(read32(cap_length+kPageSize)&1U)) { mmio=nullptr; operational=nullptr; return false; }

    if(!allocate_page(&dcbaa_physical) || !allocate_page(&command_ring_physical) ||
       !allocate_page(&event_ring_physical) || !allocate_page(&erst_physical)) {
        release_dma(); mmio=nullptr; operational=nullptr; return false;
    }
    debug_marker("XHCI_DMA_OK\n");
    auto* command_ring=static_cast<Trb*>(dma_ptr(command_ring_physical));
    auto* erst=static_cast<ErstEntry*>(dma_ptr(erst_physical));
    if(!command_ring || !erst) { release_dma(); mmio=nullptr; operational=nullptr; return false; }
    command_ring[kCommandRingEntries-1].parameter=command_ring_physical;
    command_ring[kCommandRingEntries-1].status=0;
    command_ring[kCommandRingEntries-1].control=(6U<<10)|(1U<<1)|1U;
    erst[0]={event_ring_physical,kEventRingEntries,0};

    const u32 op=cap_length;
    write64(op+kDcbaap,dcbaa_physical);
    write64(op+kCrcr,command_ring_physical|1ULL);
    write32(op+kConfig,(max_slots<8?max_slots:8));
    write32(runtime_offset+0x20,0);
    write32(runtime_offset+0x28,1);
    write64(runtime_offset+0x30,erst_physical);
    write64(runtime_offset+0x38,event_ring_physical);
    debug_marker("XHCI_RINGS_CONFIGURED\n");
    write32(op+kUsbCmd,read32(op+kUsbCmd)|kCmdRun);
    if(!wait_mask(op+kUsbSts,kStsHalted,0)) {
        write32(op+kUsbCmd,read32(op+kUsbCmd)&~kCmdRun);
        release_dma(); mmio=nullptr; operational=nullptr; return false;
    }
    debug_marker("XHCI_RUN_OK\n");
    info={version,static_cast<u8>(max_slots),static_cast<u8>(max_ports),
          read32(op+kPageSize),true};
    controller_ready=true;
    (void)hcc1;
    return true;
}
bool probe(Device& device) { return initialize_controller(device); }
void remove(Device&) {
    if(controller_ready && operational) {
        const u32 offset=static_cast<u32>(reinterpret_cast<volatile u8*>(operational)-reinterpret_cast<volatile u8*>(mmio));
        write32(offset+kUsbCmd,read32(offset+kUsbCmd)&~kCmdRun);
        (void)wait_mask(offset+kUsbSts,kStsHalted,kStsHalted);
    }
    controller_ready=false; info={}; release_dma(); unmap_mmio();
}
const Driver kDriver{"xhci-controller",
    {BusType::Pci,kAnyId,kAnyId,0x0C,0x03,0x30},probe,remove};
}
const Driver* driver(){return &kDriver;}
bool ready(){return controller_ready;}
Information information(){return info;}
}
