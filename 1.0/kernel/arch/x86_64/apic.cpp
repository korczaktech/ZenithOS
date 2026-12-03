#include <zenith/arch/x86_64/apic.hpp>
#include <zenith/arch/x86_64/registers.hpp>
#include <zenith/mm/virtual.hpp>

namespace zenith::arch::x86_64::apic {
namespace {
constexpr u32 kApicBaseMsr = 0x1B;
constexpr u64 kApicGlobalEnable = 1ULL << 11;
constexpr u64 kApicX2Mode = 1ULL << 10;
constexpr u64 kPhysicalMask = 0x000FFFFFFFFFF000ULL;
constexpr u64 kVirtualBase = 0xFFFFC00000010000ULL;
constexpr u32 kId = 0x020;
constexpr u32 kEoi = 0x0B0;
constexpr u32 kTaskPriority = 0x080;
constexpr u32 kSpuriousVector = 0x0F0;
constexpr u32 kIcrLow = 0x300;
constexpr u32 kIcrHigh = 0x310;
constexpr u32 kLvtTimer = 0x320;
constexpr u32 kInitialCount = 0x380;
constexpr u32 kCurrentCount = 0x390;
constexpr u32 kDivideConfig = 0x3E0;
extern "C" u64 zenith_interrupt_timer_ticks();
extern "C" void zenith_interrupts_mask_pic_timer();
volatile u32* registers = nullptr;
u64 physical_base = 0;
u32 local_id = 0;
volatile u64 received_ipis = 0;
bool initialized = false;
bool timer_enabled = false;
u32 timer_frequency = 0;
u64 read_msr(u32 index) {
    u32 low=0,high=0;
    asm volatile("rdmsr":"=a"(low),"=d"(high):"c"(index));
    return (static_cast<u64>(high)<<32)|low;
}
void write_msr(u32 index,u64 value) {
    asm volatile("wrmsr"::"c"(index),"a"(static_cast<u32>(value)),
                 "d"(static_cast<u32>(value>>32)):"memory");
}
u32 read_register(u32 offset) { return registers[offset/4]; }
void write_register(u32 offset,u32 value) { registers[offset/4]=value; (void)registers[offset/4]; }
bool wait_icr() {
    for(u32 i=0;i<1000000;++i) {
        if(!(read_register(kIcrLow)&(1U<<12))) return true;
        asm volatile("pause");
    }
    return false;
}
}
bool initialize() {
    if(initialized) return true;
    u64 base_msr=read_msr(kApicBaseMsr);
    if(base_msr&kApicX2Mode) return false;
    physical_base=base_msr&kPhysicalMask;
    if(!physical_base || !mm::virtual_memory::map_kernel_mmio_page(kVirtualBase,physical_base))
        return false;
    base_msr|=kApicGlobalEnable;
    write_msr(kApicBaseMsr,base_msr);
    registers=reinterpret_cast<volatile u32*>(kVirtualBase);
    write_register(kTaskPriority,0);
    write_register(kSpuriousVector,0x100U|0xFFU);
    local_id=read_register(kId)>>24;
    initialized=true;
    return true;
}
bool ready(){return initialized;}
Information information(){return {physical_base,local_id,timer_frequency,initialized,timer_enabled};}
void eoi(){if(initialized)write_register(kEoi,0);}
void handle_ipi(){__atomic_add_fetch(&received_ipis,1ULL,__ATOMIC_RELEASE);eoi();}
u64 ipi_count(){return __atomic_load_n(&received_ipis,__ATOMIC_ACQUIRE);}
bool send_ipi(u32 destination,u8 vector) {
    if(!initialized || destination>255 || vector<32) return false;
    if(!wait_icr()) return false;
    write_register(kIcrHigh,destination<<24);
    write_register(kIcrLow,static_cast<u32>(vector)|(1U<<14));
    return wait_icr();
}
bool send_init_assert(u32 destination) {
    if(!initialized||destination>255||!wait_icr()) return false;
    write_register(kIcrHigh,destination<<24);
    write_register(kIcrLow,(5U<<8)|(1U<<14)|(1U<<15));
    return wait_icr();
}
bool send_init_deassert(u32 destination) {
    if(!initialized||destination>255||!wait_icr()) return false;
    write_register(kIcrHigh,destination<<24);
    write_register(kIcrLow,(5U<<8)|(1U<<15));
    return wait_icr();
}
bool send_startup(u32 destination,u8 startup_vector) {
    if(!initialized||destination>255||!startup_vector||!wait_icr()) return false;
    write_register(kIcrHigh,destination<<24);
    write_register(kIcrLow,(6U<<8)|startup_vector|(1U<<14));
    return wait_icr();
}
bool initialize_local_cpu(u32 expected_apic_id) {
    if(!initialized||!registers||expected_apic_id>255) return false;
    const u64 base=read_msr(kApicBaseMsr);
    if((base&kApicX2Mode)||((base&kPhysicalMask)!=physical_base)) return false;
    write_msr(kApicBaseMsr,base|kApicGlobalEnable);
    write_register(kTaskPriority,0);
    write_register(kSpuriousVector,0x100U|0xFFU);
    write_register(kLvtTimer,32U|(1U<<16));
    write_register(0x350,1U<<16);
    write_register(0x360,1U<<16);
    write_register(0x370,1U<<16);
    return (read_register(kId)>>24)==expected_apic_id;
}
bool send_self_ipi(u8 vector) {
    if(!initialized || vector<32 || !wait_icr()) return false;
    write_register(kIcrLow,static_cast<u32>(vector)|(1U<<14)|(1U<<18));
    return wait_icr();
}
bool timer_active(){return timer_enabled;}
bool initialize_timer(u32 frequency_hz) {
    if(!initialized || !frequency_hz || frequency_hz>1000 || timer_enabled) return false;
    write_register(kLvtTimer,32U|(1U<<16)); // Masked one-shot during PIT calibration.
    write_register(kDivideConfig,3U); // Divide APIC input clock by 16.
    write_register(kInitialCount,0xFFFFFFFFU);
    const u64 start=zenith_interrupt_timer_ticks();
    const u64 flags=read_rflags();
    enable_interrupts();
    while(zenith_interrupt_timer_ticks()<start+10) asm volatile("hlt");
    if(!(flags&(1ULL<<9))) disable_interrupts();
    const u32 current=read_register(kCurrentCount);
    const u64 elapsed=0xFFFFFFFFULL-current;
    write_register(kInitialCount,0);
    if(elapsed<1000) return false;
    const u64 period=(elapsed*10ULL)/frequency_hz;
    if(!period || period>0xFFFFFFFFULL) return false;
    write_register(kLvtTimer,32U|(1U<<17)); // Periodic mode, vector 32.
    write_register(kInitialCount,static_cast<u32>(period));
    timer_frequency=frequency_hz;
    timer_enabled=true;
    zenith_interrupts_mask_pic_timer();
    return true;
}
bool self_test() {
    if(!initialized) return false;
    const u64 before=received_ipis;
    const u64 flags=read_rflags();
    enable_interrupts();
    const bool sent=send_self_ipi(0xF1);
    bool received=false;
    for(u32 i=0;i<1000000;++i) {
        if(received_ipis>before){received=true;break;}
        asm volatile("pause");
    }
    if(!(flags&(1ULL<<9))) disable_interrupts();
    return sent&&received&&received_ipis==before+1;
}
}
