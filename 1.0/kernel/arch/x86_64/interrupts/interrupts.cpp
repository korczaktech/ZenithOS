#include <zenith/arch/x86_64/interrupts.hpp>
#include <zenith/arch/x86_64/apic.hpp>
#include <zenith/types.hpp>
#include <zenith/arch/x86_64/registers.hpp>
#include <zenith/mm/virtual.hpp>
#include <zenith/arch/x86_64/context.hpp>
#include <zenith/kernel/scheduler.hpp>
#include <zenith/syscall/syscall.hpp>
#include <zenith/process/process.hpp>

extern "C" void zenith_isr_128();
extern "C" void zenith_arch_load_gdt(const void* descriptor);

namespace {
using zenith::u8;
using zenith::u16;
using zenith::u32;
using zenith::u64;

struct IdtGate {
    u16 offset_low;
    u16 selector;
    u8 ist;
    u8 attributes;
    u16 offset_middle;
    u32 offset_high;
    u32 reserved;
};
static_assert(sizeof(IdtGate) == 16);

struct Idtr {
    u16 limit;
    u64 base;
} __attribute__((packed));
static_assert(sizeof(Idtr) == 10);

using InterruptFrame = zenith::arch::x86_64::InterruptFrame;

alignas(16) IdtGate idt[256];
struct __attribute__((packed)) TaskStateSegment {
    u32 reserved0; u64 rsp0, rsp1, rsp2; u64 reserved1;
    u64 ist1, ist2, ist3, ist4, ist5, ist6, ist7; u64 reserved2; u16 reserved3; u16 iomap_base;
};
static_assert(sizeof(TaskStateSegment) == 104);
struct __attribute__((packed)) Gdtr { u16 limit; u64 base; };
constexpr u32 kMaximumTssCpus=256;
constexpr u64 kUserCodeGdtDescriptor=0x00AFFA000000FFFFULL;
constexpr u64 kUserDataGdtDescriptor=0x00CFF2000000FFFFULL;
static_assert(((kUserCodeGdtDescriptor>>40)&0xFFU)==0xFAU);
static_assert(((kUserDataGdtDescriptor>>40)&0xFFU)==0xF2U);
static_assert(((kUserDataGdtDescriptor>>45)&3U)==3U&&((kUserDataGdtDescriptor>>47)&1U)==1U);
alignas(16) u64 gdt[kMaximumTssCpus][7]{};
alignas(16) TaskStateSegment tss[kMaximumTssCpus]{};
bool tss_initialized[kMaximumTssCpus]{};
bool user_mode_initialized = false;
alignas(16) u8 bootstrap_privilege_stack[16 * 1024]{};
bool initialize_gdt_tss(u32 cpu_id,u64 stack_top) {
    if(cpu_id>=kMaximumTssCpus) return false;
    if(!stack_top) stack_top=reinterpret_cast<u64>(&bootstrap_privilege_stack[sizeof(bootstrap_privilege_stack)]);
    u64* cpu_gdt=gdt[cpu_id];
    TaskStateSegment& cpu_tss=tss[cpu_id];
    cpu_gdt[0]=0; cpu_gdt[1]=0x00AF9A000000FFFFULL; cpu_gdt[2]=0x00CF92000000FFFFULL;
    cpu_gdt[3]=kUserCodeGdtDescriptor; cpu_gdt[4]=kUserDataGdtDescriptor;
    cpu_tss={}; cpu_tss.rsp0=stack_top; cpu_tss.iomap_base=sizeof(TaskStateSegment);
    const u64 base=reinterpret_cast<u64>(&cpu_tss);
    constexpr u64 limit=sizeof(TaskStateSegment)-1;
    cpu_gdt[5]=(limit&0xFFFFULL)|((base&0xFFFFFFULL)<<16)|(0x89ULL<<40)|
               (((limit>>16)&0xFULL)<<48)|(((base>>24)&0xFFULL)<<56);
    cpu_gdt[6]=base>>32;
    const Gdtr descriptor{static_cast<u16>(sizeof(gdt[cpu_id])-1),
                          reinterpret_cast<u64>(&cpu_gdt[0])};
    zenith_arch_load_gdt(&descriptor);
    tss_initialized[cpu_id]=true;
    user_mode_initialized=true;
    return true;
}
volatile u64 timer_ticks = 0;
volatile u64 breakpoint_count = 0;
volatile u64 irq_self_test_ticks = 0;
volatile u64 irq_self_test_shared_ticks = 0;
void irq_self_test_handler(void*) { irq_self_test_ticks = irq_self_test_ticks + 1; }
void irq_self_test_shared_handler(void*) { irq_self_test_shared_ticks = irq_self_test_shared_ticks + 1; }
struct IrqRegistration { zenith::arch::x86_64::IrqHandler handler; void* context; };
IrqRegistration irq_handlers[16][8]{};
IrqRegistration msi_handlers[256]{};
volatile u64 msi_self_test_count=0;
void msi_self_test_handler(void*) { __atomic_add_fetch(&msi_self_test_count,1ULL,__ATOMIC_RELEASE); }
bool irq_controller_initialized = false;

constexpr u16 kPicMasterCommand = 0x20;
constexpr u16 kPicMasterData = 0x21;
constexpr u16 kPicSlaveCommand = 0xA0;
constexpr u16 kPicSlaveData = 0xA1;
constexpr u16 kPitCommand = 0x43;
constexpr u16 kPitChannel0 = 0x40;

extern "C" void* zenith_isr_stub_table[256];

inline void out8(u16 port, u8 value) {
    asm volatile("outb %0,%1" :: "a"(value), "Nd"(port));
}
inline u8 in8(u16 port) {
    u8 value;
    asm volatile("inb %1,%0" : "=a"(value) : "Nd"(port));
    return value;
}
inline void io_wait() {
    out8(0x80, 0);
}
void debug_write(const char* value) {
    while (*value) {
        const char c = *value++;
        asm volatile("outb %0,%1" :: "a"(c), "Nd"(static_cast<u16>(0xE9)));
    }
}
[[noreturn]] void interrupt_panic(u64 vector, u64 error) {
    debug_write("ZENITH_EXCEPTION vector=");
    const char digits[] = "0123456789ABCDEF";
    for (int shift = 60; shift >= 0; shift -= 4) {
        const char c = digits[(vector >> shift) & 0xF];
        asm volatile("outb %0,%1" :: "a"(c), "Nd"(static_cast<u16>(0xE9)));
    }
    debug_write(" error=");
    for (int shift = 60; shift >= 0; shift -= 4) {
        const char c = digits[(error >> shift) & 0xF];
        asm volatile("outb %0,%1" :: "a"(c), "Nd"(static_cast<u16>(0xE9)));
    }
    if (vector == 14) {
        const u64 address = zenith::arch::x86_64::read_cr2();
        debug_write(" address=");
        for (int shift = 60; shift >= 0; shift -= 4) {
            const char c = digits[(address >> shift) & 0xF];
            asm volatile("outb %0,%1" :: "a"(c), "Nd"(static_cast<u16>(0xE9)));
        }
    }
    debug_write("\n");
    zenith::arch::x86_64::halt_forever();
}
void set_gate(u8 vector, void* handler, u8 attributes = 0x8E) {
    const u64 address = reinterpret_cast<u64>(handler);
    idt[vector] = {
        static_cast<u16>(address & 0xFFFF),
        0x08,
        0,
        attributes,
        static_cast<u16>((address >> 16) & 0xFFFF),
        static_cast<u32>(address >> 32),
        0
    };
}
void load_idt() {
    const Idtr descriptor{static_cast<u16>(sizeof(idt) - 1), reinterpret_cast<u64>(&idt[0])};
    asm volatile("lidt %0" :: "m"(descriptor) : "memory");
}
extern "C" void zenith_interrupts_load_idt() { load_idt(); }
void remap_pic() {
    const u8 master_mask = in8(kPicMasterData);
    const u8 slave_mask = in8(kPicSlaveData);
    out8(kPicMasterCommand, 0x11); io_wait();
    out8(kPicSlaveCommand, 0x11); io_wait();
    out8(kPicMasterData, 0x20); io_wait();
    out8(kPicSlaveData, 0x28); io_wait();
    out8(kPicMasterData, 0x04); io_wait();
    out8(kPicSlaveData, 0x02); io_wait();
    out8(kPicMasterData, 0x01); io_wait();
    out8(kPicSlaveData, 0x01); io_wait();
    out8(kPicMasterData, master_mask);
    out8(kPicSlaveData, slave_mask);
}

void set_irq_mask(u8 irq, bool masked) {
    const u16 port = irq < 8 ? kPicMasterData : kPicSlaveData;
    const u8 bit = static_cast<u8>(1U << (irq & 7U));
    u8 mask = in8(port);
    mask = masked ? static_cast<u8>(mask | bit) : static_cast<u8>(mask & ~bit);
    out8(port, mask);
    if (!masked && irq >= 8) {
        const u8 master_mask = in8(kPicMasterData);
        out8(kPicMasterData, static_cast<u8>(master_mask & ~(1U << 2)));
    }
}
void dispatch_irq(u8 irq) {
    if(irq>=16) return;
    for(u32 slot=0;slot<8;++slot) {
        const auto registration=irq_handlers[irq][slot];
        if(registration.handler) registration.handler(registration.context);
    }
}
void send_pic_eoi(u8 irq) {
    if (irq >= 8) out8(kPicSlaveCommand, 0x20);
    out8(kPicMasterCommand, 0x20);
}
void configure_pit(u32 frequency) {
    constexpr u32 input_hz = 1193182;
    u32 divisor = input_hz / frequency;
    if (divisor < 1) divisor = 1;
    if (divisor > 65535) divisor = 65535;
    out8(kPitCommand, 0x36);
    out8(kPitChannel0, static_cast<u8>(divisor & 0xFF));
    out8(kPitChannel0, static_cast<u8>((divisor >> 8) & 0xFF));
}
}

extern "C" InterruptFrame* zenith_interrupt_dispatch(InterruptFrame* frame) {
    const u64 vector = frame->vector;
    if (vector < 32) {
        if ((frame->cs & 3ULL) == 3ULL && vector != 3) {
            const u64 address = vector == 14 ? zenith::arch::x86_64::read_cr2() : 0;
            zenith::process::fault_current(vector, frame->error_code, address);
        }
        if (vector == 3) {
            breakpoint_count = breakpoint_count + 1;
            return frame;
        }
        if (vector == 14) {
            zenith::mm::virtual_memory::record_page_fault(
                zenith::arch::x86_64::read_cr2(), frame->error_code);
        }
        interrupt_panic(vector, frame->error_code);
    }
    if (vector == zenith::syscall::kInterruptVector) {
        zenith::syscall::dispatch(frame);
        return frame;
    }
    if (vector == 48) {
        return zenith::kernel::scheduler::on_interrupt(frame);
    }
    if (vector == 32) {
        timer_ticks = timer_ticks + 1;
        dispatch_irq(0);
        if (zenith::arch::x86_64::apic::timer_active())
            zenith::arch::x86_64::apic::eoi();
        else
            out8(kPicMasterCommand, 0x20);
        return zenith::kernel::scheduler::on_interrupt(frame);
    }
    if (vector >= 33 && vector <= 47) {
        const u8 irq = static_cast<u8>(vector - 32);
        if (irq == 7) {
            out8(kPicMasterCommand, 0x0B);
            if ((in8(kPicMasterCommand) & 0x80) == 0) return frame;
        }
        if (irq == 15) {
            out8(kPicSlaveCommand, 0x0B);
            if ((in8(kPicSlaveCommand) & 0x80) == 0) {
                out8(kPicMasterCommand, 0x20);
                return frame;
            }
        }
        dispatch_irq(irq);
        send_pic_eoi(irq);
        return frame;
    }
    if (vector == 0xF1) {
        zenith::arch::x86_64::apic::handle_ipi();
        return frame;
    }
    if (vector == 0xF2) {
        zenith::arch::x86_64::apic::handle_tlb_shootdown();
        return frame;
    }
    if (vector == 0xF3) {
        zenith::arch::x86_64::apic::handle_local_timer();
        return zenith::kernel::scheduler::on_interrupt(frame);
    }
    if(vector>=0x50&&vector<=0xEF) {
        const auto registration=msi_handlers[vector];
        if(registration.handler) registration.handler(registration.context);
        zenith::arch::x86_64::apic::eoi();
        return frame;
    }
    if (vector == 255) return frame; // APIC spurious vector: no EOI.
    interrupt_panic(vector, frame->error_code);
}

extern "C" void zenith_interrupts_initialize() {
    zenith::arch::x86_64::disable_interrupts();
    (void)initialize_gdt_tss(0,0);
    for (u32 vector = 0; vector < 256; ++vector) {
        set_gate(static_cast<u8>(vector), zenith_isr_stub_table[vector]);
    }
    // DPL 3 syscall gate; every CPU owns an independent TSS and kernel stack.
    set_gate(static_cast<u8>(zenith::syscall::kInterruptVector),
             reinterpret_cast<void*>(&zenith_isr_128), 0xEE);
    load_idt();
    remap_pic();
    // Only the PIT IRQ0 is unmasked. Other hardware IRQs remain disabled
    // until their device drivers register handlers in a later phase.
    out8(kPicMasterData, 0xFE);
    out8(kPicSlaveData, 0xFF);
    irq_controller_initialized = true;
    configure_pit(100);
}

extern "C" u64 zenith_interrupt_timer_ticks() { return timer_ticks; }
extern "C" void zenith_interrupts_mask_pic_timer() {
    if (irq_controller_initialized) set_irq_mask(0, true);
}

extern "C" int zenith_interrupt_self_test() {
    const u64 before_breakpoint = breakpoint_count;
    asm volatile("int3");
    if (breakpoint_count != before_breakpoint + 1) return 1;

    if(!zenith::arch::x86_64::register_irq_handler(0,irq_self_test_handler,nullptr))
        return 3;
    if(!zenith::arch::x86_64::register_irq_handler(0,irq_self_test_shared_handler,nullptr)) {
        (void)zenith::arch::x86_64::unregister_irq_handler(0);
        return 3;
    }
    irq_self_test_ticks=0;
    irq_self_test_shared_ticks=0;
    const u64 before_timer=timer_ticks;
    zenith::arch::x86_64::enable_interrupts();
    while(timer_ticks<before_timer+3) asm volatile("hlt");
    zenith::arch::x86_64::disable_interrupts();
    const bool delivered=irq_self_test_ticks>=3&&irq_self_test_shared_ticks>=3;
    const bool first_removed=zenith::arch::x86_64::unregister_irq_handler(
        0,irq_self_test_handler,nullptr);
    const bool second_removed=zenith::arch::x86_64::unregister_irq_handler(
        0,irq_self_test_shared_handler,nullptr);
    if(!(delivered&&first_removed&&second_removed&&timer_ticks>=before_timer+3)) return 4;
    msi_self_test_count=0;
    const u8 vector=zenith::arch::x86_64::register_msi_handler(msi_self_test_handler,nullptr);
    if(!vector) return 5;
    const bool msi_sent=zenith::arch::x86_64::apic::send_self_ipi(vector);
    bool msi_received=false;
    for(u32 attempt=0;attempt<1000000;++attempt) {
        if(__atomic_load_n(&msi_self_test_count,__ATOMIC_ACQUIRE)) { msi_received=true;break; }
        asm volatile("pause");
    }
    const bool msi_removed=zenith::arch::x86_64::unregister_msi_handler(
        vector,msi_self_test_handler,nullptr);
    return msi_sent&&msi_received&&msi_removed?0:5;
}

extern "C" bool zenith_arch_initialize_cpu_tss(zenith::u64 stack_top) {
    const zenith::u32 cpu_id=zenith::arch::x86_64::apic::current_apic_id();
    if(cpu_id>=kMaximumTssCpus) return false;
    return initialize_gdt_tss(cpu_id,stack_top);
}
extern "C" void zenith_arch_set_kernel_stack(zenith::u64 stack_top) {
    const zenith::u32 cpu_id=zenith::arch::x86_64::apic::current_apic_id();
    if(user_mode_initialized&&stack_top&&cpu_id<kMaximumTssCpus&&tss_initialized[cpu_id])
        tss[cpu_id].rsp0=stack_top;
}
extern "C" bool zenith_arch_user_mode_ready() { return user_mode_initialized; }

namespace zenith::arch::x86_64 {
bool register_irq_handler(u8 irq, IrqHandler handler, void* context) {
    if(irq>=16||irq==2||!handler||!irq_controller_initialized) return false;
    const u64 flags=read_rflags();
    disable_interrupts();
    u32 free_slot=8;
    for(u32 slot=0;slot<8;++slot) {
        if(irq_handlers[irq][slot].handler==handler&&
           irq_handlers[irq][slot].context==context) {
            if(flags&(1ULL<<9)) enable_interrupts();
            return false;
        }
        if(!irq_handlers[irq][slot].handler&&free_slot==8) free_slot=slot;
    }
    if(free_slot==8) {
        if(flags&(1ULL<<9)) enable_interrupts();
        return false;
    }
    irq_handlers[irq][free_slot]={handler,context};
    set_irq_mask(irq,false);
    if(flags&(1ULL<<9)) enable_interrupts();
    return true;
}
bool unregister_irq_handler(u8 irq) {
    if(irq>=16||irq==2||!irq_controller_initialized) return false;
    const u64 flags=read_rflags();
    disable_interrupts();
    bool found=false;
    for(u32 slot=0;slot<8;++slot) {
        if(irq_handlers[irq][slot].handler) {
            irq_handlers[irq][slot]={};
            found=true;
        }
    }
    if(found&&irq!=0) set_irq_mask(irq,true);
    if(flags&(1ULL<<9)) enable_interrupts();
    return found;
}
bool unregister_irq_handler(u8 irq,IrqHandler handler,void* context) {
    if(irq>=16||irq==2||!handler||!irq_controller_initialized) return false;
    const u64 flags=read_rflags();
    disable_interrupts();
    bool found=false,any=false;
    for(u32 slot=0;slot<8;++slot) {
        auto& registration=irq_handlers[irq][slot];
        if(registration.handler==handler&&registration.context==context) {
            registration={};
            found=true;
        }
        if(registration.handler) any=true;
    }
    if(found&&!any&&irq!=0) set_irq_mask(irq,true);
    if(flags&(1ULL<<9)) enable_interrupts();
    return found;
}
u8 register_msi_handler(IrqHandler handler,void* context) {
    if(!handler||!zenith::arch::x86_64::apic::ready()) return 0;
    const u64 flags=read_rflags();disable_interrupts();
    for(u16 vector=0x50;vector<=0xEF;++vector) {
        if(vector==0x80||msi_handlers[vector].handler) continue;
        msi_handlers[vector]={handler,context};
        if(flags&(1ULL<<9)) enable_interrupts();
        return static_cast<u8>(vector);
    }
    if(flags&(1ULL<<9)) enable_interrupts();
    return 0;
}
bool unregister_msi_handler(u8 vector,IrqHandler handler,void* context) {
    if(vector<0x50||vector>0xEF||vector==0x80||!handler) return false;
    const u64 flags=read_rflags();disable_interrupts();
    auto& registration=msi_handlers[vector];
    const bool found=registration.handler==handler&&registration.context==context;
    if(found) registration={};
    if(flags&(1ULL<<9)) enable_interrupts();
    return found;
}
}
