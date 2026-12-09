#include <zenith/drivers/network/e1000.hpp>
#include <zenith/kernel/spinlock.hpp>
#include <zenith/arch/x86_64/pci.hpp>
#include <zenith/mm/physical.hpp>
#include <zenith/arch/x86_64/interrupts.hpp>
#include <zenith/arch/x86_64/apic.hpp>

namespace zenith::drivers::network::e1000 {
namespace {
constexpr u16 kVendor = 0x8086;
constexpr u16 kDevice = 0x100E;
constexpr u32 kRxCount = 8;
constexpr u32 kTxCount = 8;
constexpr u32 kBufferSize = 2048;
constexpr u32 kRegCtrl = 0x0000;
constexpr u32 kRegEerd = 0x0014;
constexpr u32 kRegIcr = 0x00C0;
constexpr u32 kRegIms = 0x00D0;
constexpr u32 kRegImc = 0x00D8;
constexpr u32 kInterruptMask = (1U<<0)|(1U<<2)|(1U<<6)|(1U<<7);
constexpr u32 kRegRctl = 0x0100;
constexpr u32 kRegTctl = 0x0400;
constexpr u32 kRegTipg = 0x0410;
constexpr u32 kRegRdbal = 0x2800;
constexpr u32 kRegRdbah = 0x2804;
constexpr u32 kRegRdlen = 0x2808;
constexpr u32 kRegRdh = 0x2810;
constexpr u32 kRegRdt = 0x2818;
constexpr u32 kRegTdbal = 0x3800;
constexpr u32 kRegTdbah = 0x3804;
constexpr u32 kRegTdlen = 0x3808;
constexpr u32 kRegTdh = 0x3810;
constexpr u32 kRegTdt = 0x3818;
constexpr u32 kRegRal = 0x5400;
constexpr u32 kRegRah = 0x5404;
constexpr u32 kCmdEop = 1U;
constexpr u32 kCmdIfcs = 2U;
constexpr u32 kCmdRs = 8U;
constexpr u32 kStatusDone = 1U;

struct __attribute__((packed, aligned(16))) RxDescriptor {
    u64 address;
    u16 length;
    u16 checksum;
    u8 status;
    u8 errors;
    u16 special;
};
struct __attribute__((packed, aligned(16))) TxDescriptor {
    u64 address;
    u16 length;
    u8 checksum_offset;
    u8 command;
    u8 status;
    u8 checksum_start;
    u16 special;
};
static_assert(sizeof(RxDescriptor) == 16);
static_assert(sizeof(TxDescriptor) == 16);

volatile u32* registers = nullptr;
RxDescriptor* rx_ring = nullptr;
TxDescriptor* tx_ring = nullptr;
u64 rx_ring_physical = 0;
u64 tx_ring_physical = 0;
u64 rx_buffers[kRxCount]{};
u64 tx_buffers[kTxCount]{};
u32 rx_head = 0;
u32 tx_tail = 0;
bool initialized = false;
bool irq_registered=false;
bool msi_enabled=false;
u8 msi_vector=0;
u8 irq_line=0xFF;
volatile u32 irq_pending=0;
volatile u64 irq_count=0;
Statistics stats{};
u8 device_mac[6]{};
zenith::kernel::synchronization::Spinlock device_lock;

u32 read_register(u32 offset) {
    return registers[offset / 4];
}
void write_register(u32 offset, u32 value) {
    registers[offset / 4] = value;
    (void)registers[offset / 4];
}
void e1000_irq_handler(void*) {
    if(!initialized||!registers) return;
    const u32 cause=read_register(kRegIcr);
    if(!cause) return;
    __atomic_fetch_or(&irq_pending,cause,__ATOMIC_RELEASE);
    __atomic_fetch_add(&irq_count,1ULL,__ATOMIC_RELAXED);
}
void io_delay() {
    for (u32 i = 0; i < 100000; ++i) asm volatile("pause");
}
void* dma_pointer(u64 physical) {
    if (!physical || physical >= 0x100000000ULL) return nullptr;
    return reinterpret_cast<void*>(physical);
}
bool allocate_dma_page(u64* physical, void** virtual_address) {
    *physical = mm::physical::allocate_frame();
    if (!*physical || *physical >= 0x100000000ULL) {
        if (*physical) mm::physical::free_frame(*physical);
        *physical = 0;
        return false;
    }
    *virtual_address = dma_pointer(*physical);
    if (!*virtual_address) {
        mm::physical::free_frame(*physical);
        *physical = 0;
        return false;
    }
    auto* bytes = static_cast<u8*>(*virtual_address);
    for (u32 i = 0; i < 4096; ++i) bytes[i] = 0;
    return true;
}
void release_dma() {
    if (rx_ring_physical) mm::physical::free_frame(rx_ring_physical);
    if (tx_ring_physical) mm::physical::free_frame(tx_ring_physical);
    rx_ring_physical = tx_ring_physical = 0;
    rx_ring = nullptr;
    tx_ring = nullptr;
    for (u32 i = 0; i < kRxCount; ++i) {
        if (rx_buffers[i]) mm::physical::free_frame(rx_buffers[i]);
        rx_buffers[i] = 0;
    }
    for (u32 i = 0; i < kTxCount; ++i) {
        if (tx_buffers[i]) mm::physical::free_frame(tx_buffers[i]);
        tx_buffers[i] = 0;
    }
}
bool read_eeprom_word(u8 address, u16* output) {
    write_register(kRegEerd, (static_cast<u32>(address) << 8) | 1U);
    for (u32 retry = 0; retry < 100000; ++retry) {
        const u32 value = read_register(kRegEerd);
        if (value & (1U << 4)) {
            *output = static_cast<u16>(value >> 16);
            return true;
        }
    }
    return false;
}
bool initialize_device(Device& device) {
    if (initialized || device.vendor_id != kVendor || device.device_id != kDevice)
        return false;
    u64 mmio = 0;
    for (u8 i = 0; i < device.resource_count; ++i) {
        const Resource& resource = device.resources[i];
        if (resource.type == ResourceType::Mmio && resource.base &&
            resource.base < 0x100000000ULL && !(resource.base & 0xFFFULL)) {
            mmio = resource.base;
            break;
        }
    }
    if (!mmio) return false;
    registers = static_cast<volatile u32*>(dma_pointer(mmio));
    if (!registers) return false;

    // PCI command: enable memory decoding and bus mastering.
    const u32 command_status = arch::x86_64::pci::read_config32(
        device.bus_number, device.slot, device.function, 0x04);
    // The PCI layer exposes the safe config-space writer below.
    if (!arch::x86_64::pci::write_config32(device.bus_number, device.slot,
            device.function, 0x04, (command_status & 0xFFFFU) | 0x0006U)) {
        registers = nullptr;
        return false;
    }

    write_register(kRegCtrl, read_register(kRegCtrl) | (1U << 26));
    io_delay();
    write_register(kRegCtrl, read_register(kRegCtrl) & ~(1U << 26));
    write_register(kRegCtrl, read_register(kRegCtrl) | (1U << 6)); // Force software link-up.
    io_delay();

    void* ring_virtual = nullptr;
    if (!allocate_dma_page(&rx_ring_physical, &ring_virtual)) return false;
    rx_ring = static_cast<RxDescriptor*>(ring_virtual);
    if (!allocate_dma_page(&tx_ring_physical, &ring_virtual)) {
        release_dma(); return false;
    }
    tx_ring = static_cast<TxDescriptor*>(ring_virtual);

    for (u32 i = 0; i < kRxCount; ++i) {
        void* buffer = nullptr;
        if (!allocate_dma_page(&rx_buffers[i], &buffer)) {
            release_dma(); return false;
        }
        rx_ring[i] = {};
        rx_ring[i].address = rx_buffers[i];
    }
    for (u32 i = 0; i < kTxCount; ++i) {
        void* buffer = nullptr;
        if (!allocate_dma_page(&tx_buffers[i], &buffer)) {
            release_dma(); return false;
        }
        tx_ring[i] = {};
        tx_ring[i].address = tx_buffers[i];
        tx_ring[i].status = kStatusDone;
    }

    u16 mac_words[3]{};
    for (u8 i = 0; i < 3; ++i) {
        if (!read_eeprom_word(i, &mac_words[i])) {
            release_dma(); registers = nullptr; return false;
        }
    }
    const u32 ral = static_cast<u32>(mac_words[0]) |
                    (static_cast<u32>(mac_words[1]) << 16);
    const u32 rah = static_cast<u32>(mac_words[2]) | (1U << 31);
    for (u32 i = 0; i < 6; ++i) device_mac[i] = static_cast<u8>(mac_words[i / 2] >> ((i & 1U) * 8));
    write_register(kRegRal, ral);
    write_register(kRegRah, rah);

    write_register(kRegRdbal, static_cast<u32>(rx_ring_physical));
    write_register(kRegRdbah, 0);
    write_register(kRegRdlen, kRxCount * sizeof(RxDescriptor));
    write_register(kRegRdh, 0);
    write_register(kRegRdt, kRxCount - 1);
    write_register(kRegTdbal, static_cast<u32>(tx_ring_physical));
    write_register(kRegTdbah, 0);
    write_register(kRegTdlen, kTxCount * sizeof(TxDescriptor));
    write_register(kRegTdh, 0);
    write_register(kRegTdt, 0);
    write_register(kRegTipg, 0x0060200AU);
    write_register(kRegRctl, (1U << 1) | (1U << 15) | (1U << 26));
    write_register(kRegTctl, (1U << 1) | (1U << 3) | (0x10U << 4) | (0x40U << 12));
    rx_head = tx_tail = 0;
    stats = {};
    initialized = true;
    write_register(kRegImc,0xFFFFFFFFU);
    (void)read_register(kRegIcr);
    msi_vector=arch::x86_64::register_msi_handler(e1000_irq_handler,nullptr);
    if(msi_vector&&arch::x86_64::pci::enable_msi(device.bus_number,device.slot,
            device.function,msi_vector,arch::x86_64::apic::current_apic_id())) {
        irq_registered=true;msi_enabled=true;
    } else {
        if(msi_vector) (void)arch::x86_64::unregister_msi_handler(msi_vector,e1000_irq_handler,nullptr);
        msi_vector=0;
        for(u8 i=0;i<device.resource_count;++i) {
            const Resource& resource=device.resources[i];
            if(resource.type!=ResourceType::Interrupt||resource.base>=16||
               resource.base==2||resource.base==0) continue;
            irq_line=static_cast<u8>(resource.base);
            if(arch::x86_64::register_irq_handler(irq_line,e1000_irq_handler,nullptr)) {
                irq_registered=true;
                write_register(kRegIms,kInterruptMask);
                break;
            }
            irq_line=0xFF;
        }
    }
    if(irq_registered) write_register(kRegIms,kInterruptMask);
    return true;
}
bool probe(Device& device) { return initialize_device(device); }
void remove(Device& device) {
    if(irq_registered) {
        if(registers) write_register(kRegImc,0xFFFFFFFFU);
        if(msi_enabled) {
            (void)arch::x86_64::pci::disable_msi(device.bus_number,device.slot,device.function);
            (void)arch::x86_64::unregister_msi_handler(msi_vector,e1000_irq_handler,nullptr);
        } else if(irq_line<16) (void)arch::x86_64::unregister_irq_handler(irq_line,e1000_irq_handler,nullptr);
        irq_registered=false;msi_enabled=false;msi_vector=0;irq_line=0xFF;
    }
    zenith::kernel::synchronization::LockGuard guard(device_lock);
    if (initialized) {
        write_register(kRegRctl, 0);
        write_register(kRegTctl, 0);
    }
    initialized = false;
    release_dma();
    registers = nullptr;
}
const Driver kDriver{
    "e1000-qemu",
    {BusType::Pci, kVendor, kDevice, 0x02, 0x00, kAnyClass},
    probe,
    remove
};
}

const Driver* driver() { return &kDriver; }
bool ready() { zenith::kernel::synchronization::LockGuard guard(device_lock); return initialized; }
bool mac_address(u8 output[6]) {
    zenith::kernel::synchronization::LockGuard guard(device_lock);
    if (!initialized || !output) return false;
    for (u32 i = 0; i < 6; ++i) output[i] = device_mac[i];
    return true;
}
Statistics statistics() {
    zenith::kernel::synchronization::LockGuard guard(device_lock);
    Statistics result=stats;
    result.interrupts=__atomic_load_n(&irq_count,__ATOMIC_RELAXED);
    result.interrupt_mode=irq_registered;
    return result;
}

Status send(const void* frame, u16 length) {
    zenith::kernel::synchronization::LockGuard guard(device_lock);
    if (!initialized) return Status::NotInitialized;
    if (!frame || length < 14 || length > 1518) return Status::InvalidArgument;
    TxDescriptor& descriptor = tx_ring[tx_tail];
    if (!(descriptor.status & kStatusDone)) return Status::Busy;
    auto* destination = static_cast<u8*>(dma_pointer(tx_buffers[tx_tail]));
    if (!destination) return Status::DeviceError;
    const auto* source = static_cast<const u8*>(frame);
    for (u16 i = 0; i < length; ++i) destination[i] = source[i];
    descriptor.length = length;
    descriptor.checksum_offset = 0;
    descriptor.command = kCmdEop | kCmdIfcs | kCmdRs;
    descriptor.status = 0;
    descriptor.checksum_start = 0;
    descriptor.special = 0;
    asm volatile("mfence" ::: "memory");
    tx_tail = (tx_tail + 1) % kTxCount;
    write_register(kRegTdt, tx_tail);
    ++stats.transmitted;
    return Status::Success;
}

Status receive(void* frame, u16 capacity, u16* received_length) {
    zenith::kernel::synchronization::LockGuard guard(device_lock);
    if (!initialized) return Status::NotInitialized;
    if (!frame || !received_length) return Status::InvalidArgument;
    *received_length = 0;
    (void)__atomic_exchange_n(&irq_pending,0U,__ATOMIC_ACQ_REL);
    RxDescriptor& descriptor = rx_ring[rx_head];
    asm volatile("mfence" ::: "memory");
    if (!(descriptor.status & kStatusDone)) return Status::Busy;
    const u16 length = descriptor.length;
    const bool valid = (descriptor.status & 0x02U) && !descriptor.errors &&
                       length >= 14 && length <= kBufferSize;
    if (!valid) {
        ++stats.receive_errors;
        ++stats.dropped;
    } else if (length > capacity) {
        ++stats.dropped;
        descriptor.status = 0;
        descriptor.errors = 0;
        write_register(kRegRdt, rx_head);
        rx_head = (rx_head + 1) % kRxCount;
        return Status::BufferTooSmall;
    } else {
        const auto* source = static_cast<const u8*>(dma_pointer(rx_buffers[rx_head]));
        auto* destination = static_cast<u8*>(frame);
        if (!source) return Status::DeviceError;
        for (u16 i = 0; i < length; ++i) destination[i] = source[i];
        *received_length = length;
        ++stats.received;
    }
    descriptor.status = 0;
    descriptor.errors = 0;
    descriptor.length = 0;
    write_register(kRegRdt, rx_head);
    rx_head = (rx_head + 1) % kRxCount;
    return valid ? Status::Success : Status::DeviceError;
}
}
