#include <zenith/arch/x86_64/apic.hpp>
#include <zenith/arch/x86_64/interrupts.hpp>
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
volatile u64 received_msi_self_test=0;
void msi_self_test_handler(void*) { __atomic_add_fetch(&received_msi_self_test,1ULL,__ATOMIC_RELEASE); }
u32 online_apic_ids[64]{};
u32 online_apic_count=0;
volatile u64 tlb_request_address=0;
volatile u64 tlb_request_generation=0;
volatile u64 tlb_ack_generation[256]{};
bool initialized = false;
bool timer_enabled = false;
u32 timer_frequency = 0;
u32 timer_initial_count = 0;
volatile u64 per_cpu_timer_ticks[256]{};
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
bool initialize_local_timer() {
    if(!initialized||!timer_initial_count) return false;
    write_register(kTaskPriority,0);
    write_register(kDivideConfig,3U);
    write_register(kLvtTimer,0xF3U|(1U<<17));
    write_register(kInitialCount,timer_initial_count);
    return (read_register(kLvtTimer)&0xFFU)==0xF3U&&read_register(kInitialCount)!=0;
}
u32 current_apic_id() {
    return initialized?read_register(kId)>>24:0xFFFFFFFFU;
}
u64 local_timer_ticks(u32 apic_id) {
    if(apic_id>=256) return 0;
    return __atomic_load_n(&per_cpu_timer_ticks[apic_id],__ATOMIC_ACQUIRE);
}
void handle_local_timer() {
    const u32 id=read_register(kId)>>24;
    if(id<256) __atomic_add_fetch(&per_cpu_timer_ticks[id],1ULL,__ATOMIC_RELEASE);
    eoi();
}
bool send_self_ipi(u8 vector) {
    if(!initialized || vector<32 || !wait_icr()) return false;
    write_register(kIcrLow,static_cast<u32>(vector)|(1U<<14)|(1U<<18));
    return wait_icr();
}

bool register_online_cpu(u32 apic_id) {
    if(!initialized||apic_id>255||apic_id==local_id) return false;
    for(u32 i=0;i<online_apic_count;++i) if(online_apic_ids[i]==apic_id) return true;
    if(online_apic_count>=64) return false;
    online_apic_ids[online_apic_count++]=apic_id;
    return true;
}
void handle_tlb_shootdown() {
    const u32 id=read_register(kId)>>24;
    const u64 generation=__atomic_load_n(&tlb_request_generation,__ATOMIC_ACQUIRE);
    const u64 address=__atomic_load_n(&tlb_request_address,__ATOMIC_ACQUIRE);
    asm volatile("invlpg (%0)"::"r"(address):"memory");
    if(id<256) __atomic_store_n(&tlb_ack_generation[id],generation,__ATOMIC_RELEASE);
    eoi();
}
bool broadcast_tlb_shootdown(u64 virtual_address) {
    if(!initialized) return true;
    if(!virtual_address) return false;
    if(!online_apic_count) return true;
    __atomic_store_n(&tlb_request_address,virtual_address,__ATOMIC_RELEASE);
    const u64 generation=__atomic_add_fetch(&tlb_request_generation,1ULL,__ATOMIC_ACQ_REL);
    for(u32 i=0;i<online_apic_count;++i)
        if(!send_ipi(online_apic_ids[i],0xF2)) return false;
    for(u32 attempt=0;attempt<10000000;++attempt) {
        bool complete=true;
        for(u32 i=0;i<online_apic_count;++i) {
            const u32 id=online_apic_ids[i];
            if(__atomic_load_n(&tlb_ack_generation[id],__ATOMIC_ACQUIRE)!=generation) {
                complete=false; break;
            }
        }
        if(complete) {
            static bool marker_logged=false;
            if(!marker_logged) {
                const char marker[]="ZENITH_SMP_TLB_SHOOTDOWN_PASS\\n";
                for(const char* p=marker;*p;++p)
                    asm volatile("outb %0,$0xE9"::"a"(*p));
                marker_logged=true;
            }
            return true;
        }
        asm volatile("pause");
    }
    return false;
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
    timer_initial_count=static_cast<u32>(period);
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
    if(!(sent&&received&&received_ipis==before+1)) return false;
    received_msi_self_test=0;
    const u8 vector=register_msi_handler(msi_self_test_handler,nullptr);
    if(!vector) return false;
    const u64 msi_flags=read_rflags();
    enable_interrupts();
    const bool msi_sent=send_self_ipi(vector);
    bool msi_received=false;
    for(u32 attempt=0;attempt<1000000;++attempt) {
        if(__atomic_load_n(&received_msi_self_test,__ATOMIC_ACQUIRE)) { msi_received=true;break; }
        asm volatile("pause");
    }
    if(!(msi_flags&(1ULL<<9))) disable_interrupts();
    const bool removed=unregister_msi_handler(vector,msi_self_test_handler,nullptr);
    return msi_sent&&msi_received&&removed;
}
}

extern "C" void zenith_arch_tlb_shootdown(zenith::u64 virtual_address) {
    (void)zenith::arch::x86_64::apic::broadcast_tlb_shootdown(virtual_address);
}
