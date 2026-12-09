#include <zenith/drivers/usb/xhci.hpp>
#include <zenith/kernel/spinlock.hpp>
#include <zenith/arch/x86_64/pci.hpp>
#include <zenith/arch/x86_64/interrupts.hpp>
#include <zenith/arch/x86_64/apic.hpp>
#include <zenith/mm/physical.hpp>
#include <zenith/mm/virtual.hpp>
#include <zenith/usb/descriptors.hpp>
#include <zenith/storage/block.hpp>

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
constexpr u32 kPortStatusBase = 0x400;
constexpr u32 kPortStride = 0x10;
constexpr u32 kPortConnected = 1U;
constexpr u32 kPortEnabled = 1U << 1;
constexpr u32 kPortReset = 1U << 4;
constexpr u32 kPortPower = 1U << 9;
constexpr u32 kPortChangeMask=(1U<<17)|(1U<<18)|(1U<<19)|(1U<<20)|(1U<<21)|(1U<<22)|(1U<<23);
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
volatile Trb* command_ring = nullptr;
volatile Trb* event_ring = nullptr;
u32 command_enqueue_index = 0;
u32 event_dequeue_index = 0;
u8 event_cycle = 1;
u32 xhci_doorbell_offset = 0;
u32 xhci_runtime_offset = 0;
u32 xhci_operational_offset = 0;
u32 xhci_context_size = 32;
struct LunResources { u32 block_size; u64 block_count; bool media_ready; };
struct SlotResources { u64 device_context; u64 input_context; u64 ep0_ring; u64 descriptor_buffer; u64 configuration_buffer; u32 ep0_enqueue_index; u8 configuration_value; u8 mass_storage_interface; u8 bulk_in_endpoint; u8 bulk_out_endpoint; u16 bulk_in_packet; u16 bulk_out_packet; u64 bulk_in_ring; u64 bulk_out_ring; u32 bulk_in_enqueue_index; u32 bulk_out_enqueue_index; u8 bulk_in_cycle; u8 bulk_out_cycle; u8 max_lun; LunResources luns[8]; u32 block_size; u64 block_count; bool media_ready; };
SlotResources slot_resources[256]{};
Information info{};
bool controller_ready = false;
u8 interrupt_line=0xFF;
bool irq_registered=false;
bool msi_enabled=false,msix_enabled=false;
u8 msi_vector=0;
u8 pci_bus=0,pci_slot=0,pci_function=0;
volatile u32 interrupt_pending=0;
u8 port_slots[256]{};
bool port_seen[256]{};
u8 port_limit=0;
zenith::kernel::synchronization::Spinlock controller_lock;
void debug_marker(const char* value) {
    while (*value) {
        const char c=*value++;
        asm volatile("outb %0,%1"::"a"(c),"Nd"(static_cast<u16>(0xE9)));
    }
}
u32 read32(u32 offset) { return mmio[offset / 4]; }
void write32(u32 offset,u32 value) { mmio[offset / 4] = value; (void)mmio[offset / 4]; }
void xhci_irq_handler(void*) {
    if(!mmio||!xhci_runtime_offset) return;
    const u32 iman=read32(xhci_runtime_offset+0x20);
    if(iman&1U) write32(xhci_runtime_offset+0x20,(iman&2U)|1U);
    if(operational) write32(xhci_operational_offset+kUsbSts,1U<<3);
    __atomic_store_n(&interrupt_pending,1U,__ATOMIC_RELEASE);
}

u64 read64(u32 offset) {
    return *reinterpret_cast<volatile u64*>(reinterpret_cast<volatile u8*>(mmio) + offset);
}
void write64(u32 offset,u64 value) {
    *reinterpret_cast<volatile u64*>(reinterpret_cast<volatile u8*>(mmio) + offset) = value;
    (void)read64(offset);
}
void read_pci_bars(u8 bus,u8 slot,u8 function,arch::x86_64::pci::Bar bars[6]) {
    for(u8 index=0;index<6;++index) {
        const u32 low=arch::x86_64::pci::read_config32(bus,slot,function,
            static_cast<u16>(0x10U+index*4U));
        if(!low||low==0xFFFFFFFFU) { bars[index]={};continue; }
        if(low&1U) bars[index]={static_cast<u64>(low&~3U),true,true,false,false};
        else {
            const u32 kind=(low>>1)&3U;
            const bool is64=kind==2U&&index+1<6;
            const u32 high=is64?arch::x86_64::pci::read_config32(bus,slot,function,
                static_cast<u16>(0x14U+index*4U)):0;
            const u64 base=static_cast<u64>(low&~0xFU)|(static_cast<u64>(high)<<32);
            bars[index]={base,base!=0,false,is64,(low&8U)!=0};
            if(is64) bars[++index]={};
        }
    }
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
bool consume_event(Trb* output) {
    if (!event_ring || !output) return false;
    const Trb event{event_ring[event_dequeue_index].parameter,
                    event_ring[event_dequeue_index].status,
                    event_ring[event_dequeue_index].control};
    if ((event.control & 1U) != event_cycle) return false;
    *output = event;
    ++event_dequeue_index;
    if (event_dequeue_index == kEventRingEntries) {
        event_dequeue_index = 0;
        event_cycle ^= 1U;
    }
    write64(xhci_runtime_offset + 0x38,
            event_ring_physical + static_cast<u64>(event_dequeue_index) * sizeof(Trb) | 8ULL);
    return true;
}
bool submit_command(u8 type, u64 parameter, u32 status, u8 slot_id,
                    u8* completed_slot = nullptr) {
    if (!command_ring || command_enqueue_index >= kCommandRingEntries - 1) return false;
    const u32 index = command_enqueue_index++;
    const u64 command_physical = command_ring_physical +
                                 static_cast<u64>(index) * sizeof(Trb);
    command_ring[index].parameter = parameter;
    command_ring[index].status = status;
    command_ring[index].control = (static_cast<u32>(type) << 10) |
                                  (static_cast<u32>(slot_id) << 24) | 1U;
    write32(xhci_doorbell_offset, 0);
    for (u32 attempt = 0; attempt < 10000000; ++attempt) {
        Trb event{};
        if (!consume_event(&event)) {
            asm volatile("pause");
            continue;
        }
        const u32 event_type = (event.control >> 10) & 0x3FU;
        if (event_type != 33 || event.parameter != command_physical) continue;
        const u8 completion_code = static_cast<u8>(event.status >> 24);
        const u8 slot = static_cast<u8>(event.control >> 24);
        if (completed_slot) *completed_slot = slot;
        return completion_code == 1;
    }
    return false;
}
bool allocate_page(u64* physical);
void* dma_ptr(u64 physical);
void release_dma();
bool control_in(u8 slot_id,u64 setup,u16 length,u64 buffer_physical) {
    if(!slot_id||!slot_resources[slot_id].ep0_ring||!length||!buffer_physical) return false;
    auto* ring=static_cast<Trb*>(dma_ptr(slot_resources[slot_id].ep0_ring));
    if(!ring) return false;
    const u32 index=slot_resources[slot_id].ep0_enqueue_index;
    if(index+3>=kCommandRingEntries-1) return false;
    constexpr u32 cycle=1U;
    ring[index]={setup,8U,(2U<<10)|(1U<<6)|(3U<<16)|(1U<<4)|cycle};
    ring[index+1]={buffer_physical,length,(3U<<10)|(1U<<16)|(1U<<4)|cycle};
    ring[index+2]={0,0,(4U<<10)|(1U<<5)|cycle};
    const u64 status_trb=slot_resources[slot_id].ep0_ring+
                         static_cast<u64>(index+2)*sizeof(Trb);
    slot_resources[slot_id].ep0_enqueue_index=index+3;
    asm volatile("" ::: "memory");
    write32(xhci_doorbell_offset+static_cast<u32>(slot_id)*4U,1U);
    for(u32 attempt=0;attempt<10000000;++attempt) {
        Trb event{};
        if(!consume_event(&event)){asm volatile("pause");continue;}
        const u32 type=(event.control>>10)&0x3FU;
        const u8 event_slot=static_cast<u8>(event.control>>24);
        const u8 endpoint=static_cast<u8>((event.control>>16)&0x1FU);
        if(type!=32||event_slot!=slot_id||endpoint!=1||event.parameter!=status_trb) continue;
        asm volatile("" ::: "memory");
        return static_cast<u8>(event.status>>24)==1;
    }
    return false;
}
bool control_out_no_data(u8 slot_id,u64 setup) {
    if(!slot_id||!slot_resources[slot_id].ep0_ring) return false;
    auto* ring=static_cast<Trb*>(dma_ptr(slot_resources[slot_id].ep0_ring));
    if(!ring) return false;
    const u32 index=slot_resources[slot_id].ep0_enqueue_index;
    if(index+2>=kCommandRingEntries-1) return false;
    constexpr u32 cycle=1U;
    ring[index]={setup,8U,(2U<<10)|(1U<<6)|(1U<<4)|cycle};
    ring[index+1]={0,0,(4U<<10)|(1U<<16)|(1U<<5)|cycle};
    const u64 status_trb=slot_resources[slot_id].ep0_ring+
                         static_cast<u64>(index+1)*sizeof(Trb);
    slot_resources[slot_id].ep0_enqueue_index=index+2;
    asm volatile("" ::: "memory");
    write32(xhci_doorbell_offset+static_cast<u32>(slot_id)*4U,1U);
    for(u32 attempt=0;attempt<10000000;++attempt) {
        Trb event{};
        if(!consume_event(&event)){asm volatile("pause");continue;}
        const u32 type=(event.control>>10)&0x3FU;
        const u8 event_slot=static_cast<u8>(event.control>>24);
        const u8 endpoint=static_cast<u8>((event.control>>16)&0x1FU);
        if(type!=32||event_slot!=slot_id||endpoint!=1||event.parameter!=status_trb) continue;
        return static_cast<u8>(event.status>>24)==1;
    }
    return false;
}
bool submit_endpoint_command(u8 type,u8 slot_id,u8 endpoint_id,u64 parameter) {
    if(!command_ring||!slot_id||!endpoint_id||endpoint_id>31||
       command_enqueue_index>=kCommandRingEntries-1) return false;
    const u32 index=command_enqueue_index++;
    const u64 command_physical=command_ring_physical+static_cast<u64>(index)*sizeof(Trb);
    command_ring[index].parameter=parameter;
    command_ring[index].status=0;
    command_ring[index].control=(static_cast<u32>(type)<<10)|
        (static_cast<u32>(endpoint_id)<<16)|(static_cast<u32>(slot_id)<<24)|1U;
    write32(xhci_doorbell_offset,0);
    for(u32 attempt=0;attempt<10000000;++attempt) {
        Trb event{};
        if(!consume_event(&event)){asm volatile("pause");continue;}
        if(((event.control>>10)&0x3FU)!=33||event.parameter!=command_physical) continue;
        return static_cast<u8>(event.status>>24)==1;
    }
    return false;
}
bool reset_bulk_endpoint(u8 slot_id,bool input) {
    SlotResources& resources=slot_resources[slot_id];
    const u8 endpoint_id=input?static_cast<u8>((resources.bulk_in_endpoint&0x0FU)*2U+1U):
                               static_cast<u8>((resources.bulk_out_endpoint&0x0FU)*2U);
    const u64 ring=input?resources.bulk_in_ring:resources.bulk_out_ring;
    u8& cycle=input?resources.bulk_in_cycle:resources.bulk_out_cycle;
    u32& enqueue=input?resources.bulk_in_enqueue_index:resources.bulk_out_enqueue_index;
    auto* trbs=static_cast<Trb*>(dma_ptr(ring));
    if(!trbs||!ring||!submit_endpoint_command(14,slot_id,endpoint_id,0)) return false;
    for(u32 i=0;i<kCommandRingEntries;++i) trbs[i]={};
    trbs[kCommandRingEntries-1]={ring,0,(6U<<10)|(1U<<1)|1U};
    enqueue=0; cycle=1;
    return submit_endpoint_command(16,slot_id,endpoint_id,ring|1ULL);
}
bool bot_reset_recovery(u8 slot_id) {
    if(!slot_id||!slot_resources[slot_id].ep0_ring) return false;
    const SlotResources& resources=slot_resources[slot_id];
    // USB Mass Storage Bulk-Only Transport reset (class/interface request).
    const u64 reset_setup=0x21ULL|(0xFFULL<<8)|
                          (static_cast<u64>(resources.mass_storage_interface)<<32);
    bool ok=control_out_no_data(slot_id,reset_setup);
    // Clear endpoint halt on both bulk pipes before resetting their xHCI state.
    const u64 clear_in=0x02ULL|(1ULL<<8)|
                       (static_cast<u64>(resources.bulk_in_endpoint)<<32);
    const u64 clear_out=0x02ULL|(1ULL<<8)|
                        (static_cast<u64>(resources.bulk_out_endpoint)<<32);
    ok=control_out_no_data(slot_id,clear_in)&&ok;
    ok=control_out_no_data(slot_id,clear_out)&&ok;
    const bool in_reset=reset_bulk_endpoint(slot_id,true);
    const bool out_reset=reset_bulk_endpoint(slot_id,false);
    debug_marker(ok&&in_reset&&out_reset?"XHCI_BOT_RESET_RECOVERY_OK\\n":
                                          "XHCI_BOT_RESET_RECOVERY_FAILED\\n");
    return ok&&in_reset&&out_reset;
}
bool probe_mass_storage(u8 slot_id);
bool bulk_transfer(u8 slot_id,bool input,u64 buffer_physical,u32 length) {
    if(!slot_id||!buffer_physical||!length||length>0x1FFFFU) return false;
    SlotResources& resources=slot_resources[slot_id];
    const u8 endpoint=input?static_cast<u8>((resources.bulk_in_endpoint&0x0FU)*2U+1U):
                            static_cast<u8>((resources.bulk_out_endpoint&0x0FU)*2U);
    const u64 ring_physical=input?resources.bulk_in_ring:resources.bulk_out_ring;
    u32& enqueue=input?resources.bulk_in_enqueue_index:resources.bulk_out_enqueue_index;
    u8& cycle=input?resources.bulk_in_cycle:resources.bulk_out_cycle;
    if(!ring_physical) return false;
    auto* ring=static_cast<Trb*>(dma_ptr(ring_physical));
    if(!ring) return false;
    if(enqueue>=kCommandRingEntries-1) {
        ring[kCommandRingEntries-1]={ring_physical,0,(6U<<10)|(1U<<1)|(cycle&1U)};
        enqueue=0;
        cycle^=1U;
    }
    const u32 index=enqueue++;
    debug_marker(input?"XHCI_BULK_IN_BEGIN\\n":"XHCI_BULK_OUT_BEGIN\\n");
    ring[index]={buffer_physical,length,(1U<<10)|(1U<<5)|(cycle&1U)};
    const u64 transfer_trb=ring_physical+static_cast<u64>(index)*sizeof(Trb);
    asm volatile("" ::: "memory");
    write32(xhci_doorbell_offset+static_cast<u32>(slot_id)*4U,endpoint);
    for(u32 attempt=0;attempt<10000000;++attempt) {
        Trb event{};
        if(!consume_event(&event)){asm volatile("pause");continue;}
        const u32 type=(event.control>>10)&0x3FU;
        const u8 event_slot=static_cast<u8>(event.control>>24);
        const u8 event_endpoint=static_cast<u8>((event.control>>16)&0x1FU);
        if(type!=32||event_slot!=slot_id||event_endpoint!=endpoint) continue;
        if(event.parameter!=transfer_trb) { debug_marker("XHCI_BULK_EVENT_POINTER_MISMATCH\\n"); continue; }
        asm volatile("" ::: "memory");
        const bool success=static_cast<u8>(event.status>>24)==1;
        debug_marker(success?"XHCI_BULK_TRANSFER_OK\\n":"XHCI_BULK_TRANSFER_ERROR\\n");
        return success;
    }
    debug_marker("XHCI_BULK_TRANSFER_TIMEOUT\\n");
    return false;
}
struct __attribute__((packed)) CommandBlockWrapper {
    u32 signature;
    u32 tag;
    u32 transfer_length;
    u8 flags;
    u8 lun;
    u8 command_length;
    u8 command[16];
};
struct __attribute__((packed)) CommandStatusWrapper {
    u32 signature;
    u32 tag;
    u32 residue;
    u8 status;
};
static_assert(sizeof(CommandBlockWrapper)==31);
static_assert(sizeof(CommandStatusWrapper)==13);
bool execute_scsi_command_once(u8 slot_id,u8 lun,u32 tag,const u8* command,u8 command_length,
                               u32 transfer_length,bool data_in,u64 cbw_physical,
                               u64 data_physical,u64 csw_physical) {
    auto* cbw=static_cast<CommandBlockWrapper*>(dma_ptr(cbw_physical));
    auto* csw=static_cast<CommandStatusWrapper*>(dma_ptr(csw_physical));
    if(!cbw||!csw||!command||!command_length||command_length>16) return false;
    *cbw={0x43425355U,tag,transfer_length,static_cast<u8>(transfer_length&&data_in?0x80U:0),lun,command_length,{}};
    for(u8 i=0;i<command_length;++i) cbw->command[i]=command[i];
    asm volatile("" ::: "memory");
    if(!bulk_transfer(slot_id,false,cbw_physical,sizeof(CommandBlockWrapper))) {
        debug_marker("XHCI_USB_BOT_CBW_FAILED\\n");
        (void)bot_reset_recovery(slot_id);
        return false;
    }
    if(transfer_length&&(!data_physical||!bulk_transfer(slot_id,data_in,data_physical,transfer_length))) {
        debug_marker("XHCI_USB_BOT_DATA_FAILED\\n");
        (void)bot_reset_recovery(slot_id);
        return false;
    }
    if(!bulk_transfer(slot_id,true,csw_physical,sizeof(CommandStatusWrapper))) {
        debug_marker("XHCI_USB_BOT_CSW_FAILED\\n");
        (void)bot_reset_recovery(slot_id);
        return false;
    }
    asm volatile("" ::: "memory");
    const bool valid=csw->signature==0x53425355U&&csw->tag==tag&&csw->status==0&&csw->residue==0;
    if(!valid) {
        debug_marker("XHCI_USB_BOT_CSW_INVALID\\n");
        (void)bot_reset_recovery(slot_id);
    }
    return valid;
}
bool execute_scsi_command(u8 slot_id,u8 lun,u32 tag,const u8* command,u8 command_length,
                          u32 transfer_length,bool data_in,u64 cbw_physical,
                          u64 data_physical,u64 csw_physical) {
    if(!command||!command_length||command_length>16||!cbw_physical||!csw_physical||
       (transfer_length&&!data_physical)) return false;
    constexpr u32 maximum_attempts=3;
    for(u32 attempt=0;attempt<maximum_attempts;++attempt) {
        if(execute_scsi_command_once(slot_id,lun,tag+attempt,command,command_length,
                                     transfer_length,data_in,cbw_physical,data_physical,csw_physical)) {
            if(attempt) debug_marker("XHCI_USB_BOT_RETRY_RECOVERED\\n");
            return true;
        }
        if(attempt+1<maximum_attempts) debug_marker("XHCI_USB_BOT_RETRY\\n");
    }
    debug_marker("XHCI_USB_BOT_RETRY_EXHAUSTED\\n");
    return false;
}
bool probe_mass_storage(u8 slot_id) {
    u64 cbw=0,data=0,csw=0;
    if(!allocate_page(&cbw)||!allocate_page(&data)||!allocate_page(&csw)) {
        if(cbw)mm::physical::free_frame(cbw);
        if(data)mm::physical::free_frame(data);
        if(csw)mm::physical::free_frame(csw);
        return false;
    }
    SlotResources& resources=slot_resources[slot_id];
    u8 max_lun=0;
    const u64 get_max_lun=0xA1ULL|(0xFEULL<<8)|
        (static_cast<u64>(resources.mass_storage_interface)<<32)|(1ULL<<48);
    if(control_in(slot_id,get_max_lun,1,data)) {
        const auto* response=static_cast<const u8*>(dma_ptr(data));
        if(response&&response[0]<8) max_lun=response[0];
        else if(response) max_lun=7;
    }
    resources.max_lun=max_lun;
    bool any_ready=false;
    const u8 inquiry[6]={0x12,0,0,0,36,0};
    const u8 capacity[10]={0x25,0,0,0,0,0,0,0,0,0};
    const u8 read10[10]={0x28,0,0,0,0,0,0,0,1,0};
    for(u8 lun=0;lun<=max_lun;++lun) {
        if(!execute_scsi_command(slot_id,lun,static_cast<u32>(1+lun*3),inquiry,6,36,true,cbw,data,csw))
            continue;
        if(!execute_scsi_command(slot_id,lun,static_cast<u32>(2+lun*3),capacity,10,8,true,cbw,data,csw))
            continue;
        const auto* response=static_cast<const u8*>(dma_ptr(data));
        if(!response) continue;
        const u32 last_lba=(static_cast<u32>(response[0])<<24)|(static_cast<u32>(response[1])<<16)|
                           (static_cast<u32>(response[2])<<8)|response[3];
        const u32 block_size=(static_cast<u32>(response[4])<<24)|(static_cast<u32>(response[5])<<16)|
                             (static_cast<u32>(response[6])<<8)|response[7];
        if(block_size!=512U||last_lba==0xFFFFFFFFU) continue;
        LunResources& media=resources.luns[lun];
        media.block_size=block_size;
        media.block_count=static_cast<u64>(last_lba)+1;
        if(!execute_scsi_command(slot_id,lun,static_cast<u32>(3+lun*3),read10,10,512,true,cbw,data,csw))
            continue;
        debug_marker("XHCI_USB_MASS_STORAGE_READ10_OK\\n");
        media.media_ready=true;
        any_ready=true;
        ++info.mass_storage_ready_devices;
        ++info.mass_storage_media_ready;
        ++info.mass_storage_sectors_read;
        if(lun==0) {
            resources.block_size=media.block_size;
            resources.block_count=media.block_count;
            resources.media_ready=true;
        }
        if(!info.mass_storage_capacity_blocks) {
            info.mass_storage_capacity_blocks=media.block_count;
            info.mass_storage_block_size=media.block_size;
        }
        debug_marker("XHCI_USB_MASS_STORAGE_LUN_READY\\n");
    }
    mm::physical::free_frame(cbw);mm::physical::free_frame(data);mm::physical::free_frame(csw);
    return any_ready;
}

bool configure_mass_storage(u8 slot_id) {
    SlotResources& resources=slot_resources[slot_id];
    if(!slot_id||!resources.bulk_in_endpoint||!resources.bulk_out_endpoint||
       !resources.bulk_in_packet||!resources.bulk_out_packet||!resources.configuration_value)
        return false;
    u64 input_context=0,bulk_in_ring=0,bulk_out_ring=0;
    if(!allocate_page(&input_context)||!allocate_page(&bulk_in_ring)||!allocate_page(&bulk_out_ring)) {
        if(input_context)mm::physical::free_frame(input_context);
        if(bulk_in_ring)mm::physical::free_frame(bulk_in_ring);
        if(bulk_out_ring)mm::physical::free_frame(bulk_out_ring);
        return false;
    }
    auto* input=static_cast<u32*>(dma_ptr(input_context));
    auto* output=static_cast<const u32*>(dma_ptr(resources.device_context));
    auto* in_ring=static_cast<Trb*>(dma_ptr(bulk_in_ring));
    auto* out_ring=static_cast<Trb*>(dma_ptr(bulk_out_ring));
    if(!input||!output||!in_ring||!out_ring) {
        mm::physical::free_frame(input_context);mm::physical::free_frame(bulk_in_ring);
        mm::physical::free_frame(bulk_out_ring);return false;
    }
    const u32 context_dwords=xhci_context_size/sizeof(u32);
    u32* slot_context=input+context_dwords;
    for(u32 i=0;i<context_dwords;++i)slot_context[i]=output[i];
    const u8 out_endpoint=static_cast<u8>((resources.bulk_out_endpoint&0x0FU)*2U);
    const u8 in_endpoint=static_cast<u8>((resources.bulk_in_endpoint&0x0FU)*2U+1U);
    if(!out_endpoint||!in_endpoint||out_endpoint>31||in_endpoint>31) {
        mm::physical::free_frame(input_context);mm::physical::free_frame(bulk_in_ring);
        mm::physical::free_frame(bulk_out_ring);return false;
    }
    const u8 max_endpoint=out_endpoint>in_endpoint?out_endpoint:in_endpoint;
    slot_context[0]=(slot_context[0]&~(31U<<27))|(static_cast<u32>(max_endpoint)<<27);
    input[1]=(1U<<0)|(1U<<out_endpoint)|(1U<<in_endpoint);
    auto set_endpoint=[&](u8 endpoint_id,u8 endpoint_type,u16 packet,u64 ring_physical) {
        u32* context=input+(static_cast<u32>(endpoint_id)+1U)*context_dwords;
        context[1]=(3U<<1)|(static_cast<u32>(endpoint_type)<<3)|(static_cast<u32>(packet)<<16);
        context[2]=static_cast<u32>(ring_physical)|1U;
        context[3]=static_cast<u32>(ring_physical>>32);
        context[4]=512U;
    };
    set_endpoint(out_endpoint,2,resources.bulk_out_packet,bulk_out_ring);
    set_endpoint(in_endpoint,6,resources.bulk_in_packet,bulk_in_ring);
    in_ring[kCommandRingEntries-1]={bulk_in_ring,0,(6U<<10)|(1U<<1)|1U};
    out_ring[kCommandRingEntries-1]={bulk_out_ring,0,(6U<<10)|(1U<<1)|1U};
    asm volatile("" ::: "memory");
    const bool configured=submit_command(12,input_context,0,slot_id);
    mm::physical::free_frame(input_context);
    if(!configured) {
        mm::physical::free_frame(bulk_in_ring);mm::physical::free_frame(bulk_out_ring);
        return false;
    }
    resources.bulk_in_ring=bulk_in_ring;
    resources.bulk_out_ring=bulk_out_ring;
    resources.bulk_in_enqueue_index=0;
    resources.bulk_out_enqueue_index=0;
    resources.bulk_in_cycle=1;
    resources.bulk_out_cycle=1;
    const u64 set_configuration=(9ULL<<8)|(static_cast<u64>(resources.configuration_value)<<16);
    if(!control_out_no_data(slot_id,set_configuration)) return false;
    ++info.configured_devices;
    debug_marker("XHCI_USB_MASS_STORAGE_CONFIGURED\\n");
    return probe_mass_storage(slot_id);
}

bool read_device_descriptor(u8 slot_id) {
    if(!slot_id||!slot_resources[slot_id].ep0_ring) return false;
    u64 buffer=0;
    if(!allocate_page(&buffer)) return false;
    const u64 setup=0x80ULL|(6ULL<<8)|(0x0100ULL<<16)|(18ULL<<48);
    if(!control_in(slot_id,setup,18,buffer)) { mm::physical::free_frame(buffer); return false; }
    const auto* descriptor=static_cast<const u8*>(dma_ptr(buffer));
    if(!descriptor||descriptor[0]!=18||descriptor[1]!=1) {
        mm::physical::free_frame(buffer); return false;
    }
    slot_resources[slot_id].descriptor_buffer=buffer;
    ++info.device_descriptors_read;
    debug_marker("XHCI_USB_DEVICE_DESCRIPTOR_READ\\n");
    return true;
}
struct EndpointScan {
    u8 configuration_value=0;
    u8 interface_number=0;
    bool mass_storage=false;
    bool mass_storage_found=false;
    u8 bulk_in=0;
    u8 bulk_out=0;
    u16 bulk_in_packet=0;
    u16 bulk_out_packet=0;
};
bool scan_usb_descriptor(void* context,const zenith::usb::Descriptor& descriptor) {
    auto* scan=static_cast<EndpointScan*>(context);
    const u8* bytes=descriptor.bytes;
    if(!scan||!bytes||descriptor.length<2) return false;
    if(descriptor.type==2&&descriptor.length>=9) scan->configuration_value=bytes[5];
    if(descriptor.type==4&&descriptor.length>=9) {
        scan->mass_storage=bytes[5]==8&&bytes[6]==6&&bytes[7]==0x50;
        if(scan->mass_storage) { scan->mass_storage_found=true; scan->interface_number=bytes[2]; }
    } else if(descriptor.type==5&&descriptor.length>=7&&scan->mass_storage&&
              (bytes[3]&3U)==2U) {
        const u8 endpoint=bytes[2];
        const u16 packet=static_cast<u16>((bytes[4]|(static_cast<u16>(bytes[5])<<8))&0x07FFU);
        if(endpoint&0x80U) { scan->bulk_in=endpoint; scan->bulk_in_packet=packet; }
        else { scan->bulk_out=endpoint; scan->bulk_out_packet=packet; }
    }
    return true;
}
bool read_configuration_descriptor(u8 slot_id) {
    if(!slot_id||!slot_resources[slot_id].ep0_ring) return false;
    u64 buffer=0;
    if(!allocate_page(&buffer)) return false;
    const u64 header_setup=0x80ULL|(6ULL<<8)|(0x0200ULL<<16)|(9ULL<<48);
    if(!control_in(slot_id,header_setup,9,buffer)) { mm::physical::free_frame(buffer); return false; }
    auto* descriptor=static_cast<u8*>(dma_ptr(buffer));
    if(!descriptor||descriptor[0]!=9||descriptor[1]!=2) {
        mm::physical::free_frame(buffer); return false;
    }
    const u16 total=static_cast<u16>(descriptor[2]|(static_cast<u16>(descriptor[3])<<8));
    if(total<9||total>4096) { mm::physical::free_frame(buffer); return false; }
    const u64 full_setup=0x80ULL|(6ULL<<8)|(0x0200ULL<<16)|(static_cast<u64>(total)<<48);
    if(!control_in(slot_id,full_setup,total,buffer)) { mm::physical::free_frame(buffer); return false; }
    u32 descriptor_count=0,interface_count=0,endpoint_count=0;
    if(zenith::usb::validate_configuration(descriptor,total,&descriptor_count,&interface_count,&endpoint_count)!=zenith::usb::Status::Success||
       !descriptor_count||!interface_count||!endpoint_count) {
        mm::physical::free_frame(buffer); return false;
    }
    EndpointScan scan{};
    u32 walked=0;
    if(zenith::usb::walk_descriptors(descriptor,total,scan_usb_descriptor,&scan,&walked)!=zenith::usb::Status::Success) {
        mm::physical::free_frame(buffer); return false;
    }
    slot_resources[slot_id].configuration_buffer=buffer;
    slot_resources[slot_id].configuration_value=scan.configuration_value;
    slot_resources[slot_id].mass_storage_interface=scan.interface_number;
    slot_resources[slot_id].bulk_in_endpoint=scan.bulk_in;
    slot_resources[slot_id].bulk_out_endpoint=scan.bulk_out;
    slot_resources[slot_id].bulk_in_packet=scan.bulk_in_packet;
    slot_resources[slot_id].bulk_out_packet=scan.bulk_out_packet;
    ++info.configuration_descriptors_read;
    debug_marker("XHCI_USB_CONFIGURATION_READ\\n");
    if(scan.mass_storage_found&&scan.bulk_in&&scan.bulk_out) {
        ++info.mass_storage_interfaces;
        debug_marker("XHCI_USB_MASS_STORAGE_ENDPOINTS\\n");
        (void)configure_mass_storage(slot_id);
    }
    return true;
}
bool address_device(u8 slot_id, u8 port_id, u8 speed) {
    if (!slot_id || slot_resources[slot_id].device_context) return false;
    u64 device_context = 0, input_context = 0, ep0_ring = 0;
    if (!allocate_page(&device_context) || !allocate_page(&input_context) ||
        !allocate_page(&ep0_ring)) {
        if (device_context) mm::physical::free_frame(device_context);
        if (input_context) mm::physical::free_frame(input_context);
        if (ep0_ring) mm::physical::free_frame(ep0_ring);
        return false;
    }
    auto* dcbaa = static_cast<volatile u64*>(dma_ptr(dcbaa_physical));
    auto* input = static_cast<u32*>(dma_ptr(input_context));
    auto* ring = static_cast<Trb*>(dma_ptr(ep0_ring));
    if (!dcbaa || !input || !ring) {
        mm::physical::free_frame(device_context);
        mm::physical::free_frame(input_context);
        mm::physical::free_frame(ep0_ring);
        return false;
    }
    const u32 context_dwords = xhci_context_size / sizeof(u32);
    u32* slot_context = input + context_dwords;
    u32* ep0_context = slot_context + context_dwords;
    input[1] = 0x3U; // Add Slot Context and EP0 Context.
    slot_context[0] = (static_cast<u32>(speed) << 20) | (1U << 27);
    slot_context[1] = static_cast<u32>(port_id) << 16;
    const u32 max_packet = speed <= 2 ? 8U : (speed == 3 ? 64U : 512U);
    ep0_context[1] = (3U << 1) | (4U << 3) | (max_packet << 16);
    ep0_context[2] = static_cast<u32>(ep0_ring) | 1U;
    ep0_context[3] = static_cast<u32>(ep0_ring >> 32);
    ep0_context[4] = 8U;
    ring[kCommandRingEntries - 1].parameter = ep0_ring;
    ring[kCommandRingEntries - 1].status = 0;
    ring[kCommandRingEntries - 1].control = (6U << 10) | (1U << 1) | 1U;
    dcbaa[slot_id] = device_context;
    if (!submit_command(11, input_context, 0, slot_id)) {
        dcbaa[slot_id] = 0;
        mm::physical::free_frame(device_context);
        mm::physical::free_frame(input_context);
        mm::physical::free_frame(ep0_ring);
        return false;
    }
    slot_resources[slot_id] = {};
    slot_resources[slot_id].device_context=device_context;
    slot_resources[slot_id].input_context=input_context;
    slot_resources[slot_id].ep0_ring=ep0_ring;
    ++info.addressed_devices;
    debug_marker("XHCI_USB_DEVICE_ADDRESSED\\n");
    if (read_device_descriptor(slot_id)) (void)read_configuration_descriptor(slot_id);
    return true;
}
bool enumerate_port(u32 port) {
    if(!port||port>=256||port_slots[port]) return false;
    const u32 offset=xhci_operational_offset+kPortStatusBase+(port-1)*kPortStride;
    u32 status=read32(offset);
    if(!(status&kPortConnected)) return false;
    const u32 speed=(status>>10)&0xFU;
    const u32 reset_bit=speed>=4?(1U<<31):kPortReset;
    write32(offset,kPortPower|reset_bit);
    bool reset_complete=false;
    for(u32 attempt=0;attempt<10000000;++attempt) {
        status=read32(offset);
        if(!(status&reset_bit)){reset_complete=true;break;}
        asm volatile("pause");
    }
    if(!reset_complete||!(status&kPortEnabled)) return false;
    u8 slot_id=0;
    if(!submit_command(9,0,0,0,&slot_id)||!slot_id) return false;
    ++info.enabled_slots;
    debug_marker("XHCI_USB_SLOT_ENABLED\\n");
    if(!address_device(slot_id,static_cast<u8>(port),static_cast<u8>(speed))) {
        (void)submit_command(10,0,0,slot_id,nullptr);
        if(info.enabled_slots) --info.enabled_slots;
        return false;
    }
    port_slots[port]=slot_id;
    return true;
}
void enumerate_connected_ports(u8 max_ports) {
    info.connected_ports=0;
    info.enabled_slots=0;
    info.addressed_devices=0;
    info.device_descriptors_read=0;
    info.configuration_descriptors_read=0;
    for(u32 port=0;port<256;++port){port_slots[port]=0;port_seen[port]=false;}
    const u32 limit=(kMmioSpan-xhci_operational_offset-kPortStatusBase)/kPortStride;
    if(max_ports>limit)max_ports=static_cast<u8>(limit);
    port_limit=max_ports;
    for(u32 port=1;port<=max_ports;++port) {
        const u32 offset=xhci_operational_offset+kPortStatusBase+(port-1)*kPortStride;
        const u32 status=read32(offset);
        if(!(status&kPortConnected))continue;
        port_seen[port]=true;
        ++info.connected_ports;
        debug_marker("XHCI_USB_PORT_CONNECTED\\n");
        (void)enumerate_port(port);
    }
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
void release_slot_resources(u8 slot) {
    if(!slot) return;
    auto* dcbaa=static_cast<volatile u64*>(dma_ptr(dcbaa_physical));
    if(dcbaa) dcbaa[slot]=0;
    SlotResources& resources=slot_resources[slot];
    if(resources.device_context)mm::physical::free_frame(resources.device_context);
    if(resources.input_context)mm::physical::free_frame(resources.input_context);
    if(resources.ep0_ring)mm::physical::free_frame(resources.ep0_ring);
    if(resources.descriptor_buffer)mm::physical::free_frame(resources.descriptor_buffer);
    if(resources.configuration_buffer)mm::physical::free_frame(resources.configuration_buffer);
    if(resources.bulk_in_ring)mm::physical::free_frame(resources.bulk_in_ring);
    if(resources.bulk_out_ring)mm::physical::free_frame(resources.bulk_out_ring);
    resources={};
}
void release_dma() {
    for(u32 slot=1;slot<256;++slot)
        if(slot_resources[slot].device_context)release_slot_resources(static_cast<u8>(slot));
    for(u32 port=0;port<256;++port){port_slots[port]=0;port_seen[port]=false;}
    port_limit=0;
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
    interrupt_line=0xFF;irq_registered=false;msi_enabled=false;msix_enabled=false;msi_vector=0;
    pci_bus=device.bus_number;pci_slot=device.slot;pci_function=device.function;
    for(u8 i=0;i<device.resource_count;++i) {
        const Resource& r=device.resources[i];
        if(r.type==ResourceType::Mmio && r.base &&
           r.base <= 0x000FFFFFFFFFF000ULL && r.base + kMmioSpan > r.base) base=r.base;
        else if(r.type==ResourceType::Interrupt&&r.base<16)
            interrupt_line=static_cast<u8>(r.base);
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
        unmap_mmio(); return false;
    }
    debug_marker("XHCI_CAPS_OK\n");
    xhci_context_size = (hcc1 & (1U << 2)) ? 64U : 32U;
    const u32 scratchpads=((hcs2>>27)&0x1FU)<<5 | ((hcs2>>21)&0x1FU);
    if(scratchpads) { debug_marker("XHCI_SCRATCHPADS_UNSUPPORTED\n"); unmap_mmio(); return false; }
    operational=reinterpret_cast<volatile u32*>(reinterpret_cast<volatile u8*>(mmio)+cap_length);
    const u32 max_slots= hcs1&0xFFU;
    const u32 max_ports=(hcs1>>24)&0xFFU;
    if(!max_slots || !(read32(cap_length+kPageSize)&1U)) { unmap_mmio(); return false; }

    debug_marker("XHCI_PAGESIZE_OK\n");
    if((read32(cap_length+kUsbSts)&kStsHalted)==0) {
        // Stop a controller that firmware left running, then wait for halt.
        write32(cap_length+kUsbCmd,read32(cap_length+kUsbCmd)&~kCmdRun);
        if(!wait_mask(cap_length+kUsbSts,kStsHalted,kStsHalted)) {
            unmap_mmio(); return false;
        }
    }
    debug_marker("XHCI_HALTED\n");
    write32(cap_length+kUsbCmd,read32(cap_length+kUsbCmd)|kCmdReset);
    if(!wait_mask(cap_length+kUsbCmd,kCmdReset,0) ||
       !wait_mask(cap_length+kUsbSts,kStsControllerNotReady,0)) {
        unmap_mmio(); return false;
    }
    debug_marker("XHCI_RESET_OK\n");
    if(!(read32(cap_length+kPageSize)&1U)) { unmap_mmio(); return false; }

    if(!allocate_page(&dcbaa_physical) || !allocate_page(&command_ring_physical) ||
       !allocate_page(&event_ring_physical) || !allocate_page(&erst_physical)) {
        release_dma(); unmap_mmio(); return false;
    }
    debug_marker("XHCI_DMA_OK\n");
    command_ring=static_cast<volatile Trb*>(dma_ptr(command_ring_physical));
    event_ring=static_cast<volatile Trb*>(dma_ptr(event_ring_physical));
    auto* erst=static_cast<ErstEntry*>(dma_ptr(erst_physical));
    if(!command_ring || !event_ring || !erst) { release_dma(); unmap_mmio(); return false; }
    command_enqueue_index=0; event_dequeue_index=0; event_cycle=1;
    command_ring[kCommandRingEntries-1].parameter=command_ring_physical;
    command_ring[kCommandRingEntries-1].status=0;
    command_ring[kCommandRingEntries-1].control=(6U<<10)|(1U<<1)|1U;
    erst[0]={event_ring_physical,kEventRingEntries,0};

    const u32 op=cap_length;
    xhci_operational_offset=op;
    xhci_doorbell_offset=doorbell_offset;
    xhci_runtime_offset=runtime_offset;
    write64(op+kDcbaap,dcbaa_physical);
    write64(op+kCrcr,command_ring_physical|1ULL);
    write32(op+kConfig,(max_slots<8?max_slots:8));
    write32(runtime_offset+0x20,0);
    write32(runtime_offset+0x24,0);
    write32(runtime_offset+0x28,1);
    write64(runtime_offset+0x30,erst_physical);
    write64(runtime_offset+0x38,event_ring_physical);
    msi_vector=zenith::arch::x86_64::register_msi_handler(xhci_irq_handler,nullptr);
    if(msi_vector) {
        arch::x86_64::pci::Bar bars[6]{};
        read_pci_bars(device.bus_number,device.slot,device.function,bars);
        msix_enabled=arch::x86_64::pci::enable_msix(device.bus_number,device.slot,
            device.function,bars,6,msi_vector,arch::x86_64::apic::current_apic_id());
        if(!msix_enabled) {
            (void)arch::x86_64::pci::disable_msix(device.bus_number,device.slot,device.function);
            msi_enabled=arch::x86_64::pci::enable_msi(device.bus_number,device.slot,
                device.function,msi_vector,arch::x86_64::apic::current_apic_id());
        }
        irq_registered=msix_enabled||msi_enabled;
        if(!irq_registered) {
            (void)arch::x86_64::unregister_msi_handler(msi_vector,xhci_irq_handler,nullptr);
            msi_vector=0;
        }
    }
    if(!irq_registered) irq_registered=interrupt_line<16&&
        zenith::arch::x86_64::register_irq_handler(interrupt_line,xhci_irq_handler,nullptr);
    if(irq_registered) write32(runtime_offset+0x20,3U);
    debug_marker(msix_enabled?"XHCI_MSIX_ENABLED\\n":
        (msi_enabled?"XHCI_MSI_ENABLED\\n":
        (irq_registered?"XHCI_LEGACY_IRQ_ENABLED\\n":"XHCI_IRQ_POLL_FALLBACK\\n")));
    debug_marker("XHCI_RINGS_CONFIGURED\n");
    write32(op+kUsbCmd,read32(op+kUsbCmd)|kCmdRun|(irq_registered?(1U<<2):0));
    if(!wait_mask(op+kUsbSts,kStsHalted,0)) {
        write32(op+kUsbCmd,read32(op+kUsbCmd)&~(kCmdRun|(1U<<2)));
        if(msix_enabled) (void)arch::x86_64::pci::disable_msix(pci_bus,pci_slot,pci_function);
        else if(msi_enabled) (void)arch::x86_64::pci::disable_msi(pci_bus,pci_slot,pci_function);
        if(msi_vector) (void)arch::x86_64::unregister_msi_handler(msi_vector,xhci_irq_handler,nullptr);
        else if(irq_registered&&interrupt_line<16)
            (void)zenith::arch::x86_64::unregister_irq_handler(interrupt_line,xhci_irq_handler,nullptr);
        irq_registered=false;msi_enabled=false;msix_enabled=false;msi_vector=0;
        release_dma(); unmap_mmio(); return false;
    }
    debug_marker("XHCI_RUN_OK\n");
    info={};
    info.version=version;
    info.max_slots=static_cast<u8>(max_slots);
    info.max_ports=static_cast<u8>(max_ports);
    info.page_size_mask=read32(op+kPageSize);
    info.running=true;
    enumerate_connected_ports(static_cast<u8>(max_ports));
    controller_ready=true;
    (void)hcc1;
    return true;
}
bool probe(Device& device) { return initialize_controller(device); }
void remove(Device&) {
    if(irq_registered) {
        if(mmio&&xhci_runtime_offset) write32(xhci_runtime_offset+0x20,0);
        if(operational) write32(xhci_operational_offset+kUsbCmd,
                                read32(xhci_operational_offset+kUsbCmd)&~(kCmdRun|(1U<<2)));
        if(msix_enabled) (void)arch::x86_64::pci::disable_msix(pci_bus,pci_slot,pci_function);
        else if(msi_enabled) (void)arch::x86_64::pci::disable_msi(pci_bus,pci_slot,pci_function);
        if(msi_vector) (void)arch::x86_64::unregister_msi_handler(msi_vector,xhci_irq_handler,nullptr);
        else if(interrupt_line<16)
            (void)zenith::arch::x86_64::unregister_irq_handler(interrupt_line,xhci_irq_handler,nullptr);
        irq_registered=false;msi_enabled=false;msix_enabled=false;msi_vector=0;
    }
    zenith::kernel::synchronization::LockGuard guard(controller_lock);
    if(controller_ready && operational) {
        const u32 offset=static_cast<u32>(reinterpret_cast<volatile u8*>(operational)-reinterpret_cast<volatile u8*>(mmio));
        write32(offset+kUsbCmd,read32(offset+kUsbCmd)&~kCmdRun);
        (void)wait_mask(offset+kUsbSts,kStsHalted,kStsHalted);
    }
    controller_ready=false; info={}; release_dma(); unmap_mmio();
    command_ring=nullptr; event_ring=nullptr; command_enqueue_index=0; event_dequeue_index=0;
}
const Driver kDriver{"xhci-controller",
    {BusType::Pci,kAnyId,kAnyId,0x0C,0x03,0x30},probe,remove};
}
const Driver* driver(){return &kDriver;}

namespace {
storage::BlockStatus usb_mass_storage_read(void* context,u64 lba,u32 count,void* output) {
    zenith::kernel::synchronization::LockGuard guard(controller_lock);
    const u64 encoded=reinterpret_cast<u64>(context);
    const u8 slot=static_cast<u8>((encoded>>8)&0xFFU);
    const u8 lun=static_cast<u8>(encoded&0xFFU);
    if(!slot||lun>=8||!output||!count||count>32) return storage::BlockStatus::InvalidArgument;
    SlotResources& resources=slot_resources[slot];
    LunResources& media=resources.luns[lun];
    if(!media.media_ready||media.block_size!=512U||lba>=media.block_count||
       static_cast<u64>(count)>media.block_count-lba||lba>0xFFFFFFFFULL||
       static_cast<u64>(count)>0x100000000ULL-lba) return storage::BlockStatus::OutOfRange;
    u64 cbw=0,data=0,csw=0;
    if(!allocate_page(&cbw)||!allocate_page(&data)||!allocate_page(&csw)) {
        if(cbw) mm::physical::free_frame(cbw);
        if(data) mm::physical::free_frame(data);
        if(csw) mm::physical::free_frame(csw);
        return storage::BlockStatus::IoError;
    }
    auto* destination=static_cast<u8*>(output);
    bool ok=true;
    static u32 tag=10;
    for(u32 i=0;i<count&&ok;++i) {
        const u32 sector=static_cast<u32>(lba+i);
        const u8 cdb[10]={0x28,0,static_cast<u8>(sector>>24),static_cast<u8>(sector>>16),
                          static_cast<u8>(sector>>8),static_cast<u8>(sector),0,0,1,0};
        ok=execute_scsi_command(slot,lun,tag++,cdb,10,512,true,cbw,data,csw);
        if(ok) {
            const auto* source=static_cast<const u8*>(dma_ptr(data));
            if(!source) ok=false;
            else for(u32 b=0;b<512;++b) destination[static_cast<u64>(i)*512+b]=source[b];
        }
    }
    mm::physical::free_frame(cbw);mm::physical::free_frame(data);mm::physical::free_frame(csw);
    if(ok) info.mass_storage_sectors_read+=static_cast<u8>(count);
    return ok?storage::BlockStatus::Success:storage::BlockStatus::IoError;
}
storage::BlockStatus usb_mass_storage_write(void* context,u64 lba,u32 count,const void* input) {
    zenith::kernel::synchronization::LockGuard guard(controller_lock);
    const u64 encoded=reinterpret_cast<u64>(context);
    const u8 slot=static_cast<u8>((encoded>>8)&0xFFU);
    const u8 lun=static_cast<u8>(encoded&0xFFU);
    if(!slot||lun>=8||!input||!count||count>32) return storage::BlockStatus::InvalidArgument;
    LunResources& media=slot_resources[slot].luns[lun];
    if(!media.media_ready||media.block_size!=512U||lba>=media.block_count||
       static_cast<u64>(count)>media.block_count-lba||lba>0xFFFFFFFFULL||
       static_cast<u64>(count)>0x100000000ULL-lba) return storage::BlockStatus::OutOfRange;
    u64 cbw=0,data=0,csw=0;
    if(!allocate_page(&cbw)||!allocate_page(&data)||!allocate_page(&csw)) {
        if(cbw)mm::physical::free_frame(cbw);
        if(data)mm::physical::free_frame(data);
        if(csw)mm::physical::free_frame(csw);
        return storage::BlockStatus::IoError;
    }
    const auto* source=static_cast<const u8*>(input);
    auto* dma=static_cast<u8*>(dma_ptr(data));
    bool ok=dma!=nullptr;
    static u32 tag=1000;
    for(u32 i=0;i<count&&ok;++i) {
        for(u32 b=0;b<512;++b) dma[b]=source[static_cast<u64>(i)*512+b];
        const u32 sector=static_cast<u32>(lba+i);
        const u8 cdb[10]={0x2A,0,static_cast<u8>(sector>>24),static_cast<u8>(sector>>16),
                          static_cast<u8>(sector>>8),static_cast<u8>(sector),0,0,1,0};
        ok=execute_scsi_command(slot,lun,tag++,cdb,10,512,false,cbw,data,csw);
    }
    mm::physical::free_frame(cbw);mm::physical::free_frame(data);mm::physical::free_frame(csw);
    return ok?storage::BlockStatus::Success:storage::BlockStatus::IoError;
}
storage::BlockStatus usb_mass_storage_flush(void* context) {
    zenith::kernel::synchronization::LockGuard guard(controller_lock);
    const u64 encoded=reinterpret_cast<u64>(context);
    const u8 slot=static_cast<u8>((encoded>>8)&0xFFU);
    const u8 lun=static_cast<u8>(encoded&0xFFU);
    if(!slot||lun>=8||!slot_resources[slot].luns[lun].media_ready)
        return storage::BlockStatus::InvalidArgument;
    u64 cbw=0,csw=0;
    if(!allocate_page(&cbw)||!allocate_page(&csw)) {
        if(cbw) mm::physical::free_frame(cbw);
        if(csw) mm::physical::free_frame(csw);
        return storage::BlockStatus::IoError;
    }
    const u8 cdb[10]={0x35,0,0,0,0,0,0,0,0,0};
    static u32 tag=2000;
    const bool ok=execute_scsi_command(slot,lun,tag++,cdb,10,0,false,cbw,0,csw);
    mm::physical::free_frame(cbw);mm::physical::free_frame(csw);
    return ok?storage::BlockStatus::Success:storage::BlockStatus::IoError;
}

}
u32 block_device_count() {
    zenith::kernel::synchronization::LockGuard guard(controller_lock);
    if(!controller_ready) return 0;
    u32 count=0;
    for(u32 slot=1;slot<256;++slot)
        for(u32 lun=0;lun<8;++lun)
            if(slot_resources[slot].device_context&&slot_resources[slot].luns[lun].media_ready)
                ++count;
    return count;
}
bool block_device_at(u32 index,storage::BlockDevice* output) {
    zenith::kernel::synchronization::LockGuard guard(controller_lock);
    if(!controller_ready||!output) return false;
    u32 current=0;
    for(u32 slot=1;slot<256;++slot) {
        const SlotResources& resources=slot_resources[slot];
        if(!resources.device_context) continue;
        for(u32 lun=0;lun<8;++lun) {
            const LunResources& media=resources.luns[lun];
            if(!media.media_ready||media.block_size!=512U||!media.block_count) continue;
            if(current++!=index) continue;
            const u64 encoded=(static_cast<u64>(slot)<<8)|lun;
            *output={reinterpret_cast<void*>(encoded),media.block_count,media.block_size,
                     usb_mass_storage_read,usb_mass_storage_write,usb_mass_storage_flush};
            return storage::valid(*output);
        }
    }
    return false;
}
bool block_device(storage::BlockDevice* output) { return block_device_at(0,output); }
void poll() {
    if(!controller_ready||!mmio||!port_limit) return;
    zenith::kernel::synchronization::LockGuard guard(controller_lock);
    Trb event{}; u32 drained=0;
    while(drained<kEventRingEntries&&consume_event(&event)) ++drained;
    __atomic_store_n(&interrupt_pending,0U,__ATOMIC_RELEASE);
    for(u32 port=1;port<=port_limit;++port) {
        const u32 offset=xhci_operational_offset+kPortStatusBase+(port-1)*kPortStride;
        const u32 status=read32(offset);
        const u32 changes=status&kPortChangeMask;
        if(changes)write32(offset,changes);
        if(!(status&kPortConnected)) {
            if(port_seen[port]) {
                port_seen[port]=false;
                if(info.connected_ports)--info.connected_ports;
            }
            const u8 slot=port_slots[port];
            if(!slot)continue;
            if(!submit_command(10,0,0,slot,nullptr))continue;
            const SlotResources& resources=slot_resources[slot];
            u32 media_count=0;
            for(const auto& lun:resources.luns)if(lun.media_ready)++media_count;
            info.mass_storage_ready_devices=info.mass_storage_ready_devices>media_count?
                info.mass_storage_ready_devices-media_count:0;
            info.mass_storage_media_ready=info.mass_storage_media_ready>media_count?
                info.mass_storage_media_ready-media_count:0;
            if(info.addressed_devices)--info.addressed_devices;
            if(info.enabled_slots)--info.enabled_slots;
            release_slot_resources(slot);
            port_slots[port]=0;
            info.mass_storage_capacity_blocks=0;
            info.mass_storage_block_size=0;
            for(u32 candidate=1;candidate<256&&!info.mass_storage_capacity_blocks;++candidate)
                for(const auto& lun:slot_resources[candidate].luns)
                    if(lun.media_ready) {
                        info.mass_storage_capacity_blocks=lun.block_count;
                        info.mass_storage_block_size=lun.block_size;
                        break;
                    }
            debug_marker("XHCI_USB_HOTPLUG_REMOVE\\n");
            continue;
        }
        if(!port_seen[port]) {
            port_seen[port]=true;
            ++info.connected_ports;
            debug_marker("XHCI_USB_HOTPLUG_CONNECT\\n");
            (void)enumerate_port(port);
        } else if(!port_slots[port]&&changes) {
            (void)enumerate_port(port);
        }
    }
}

bool ready(){zenith::kernel::synchronization::LockGuard guard(controller_lock);return controller_ready;}
Information information(){zenith::kernel::synchronization::LockGuard guard(controller_lock);return info;}
}
