#pragma once

#include <zenith/types.hpp>

namespace zenith::arch::x86_64 {

extern "C" void zenith_interrupts_initialize();
extern "C" int zenith_interrupt_self_test();
extern "C" u64 zenith_interrupt_timer_ticks();
extern "C" bool zenith_arch_initialize_cpu_tss(u64 bootstrap_stack_top = 0);
extern "C" void zenith_arch_set_kernel_stack(u64 stack_top);
extern "C" bool zenith_arch_user_mode_ready();

using IrqHandler = void (*)(void* context);
bool register_irq_handler(u8 irq, IrqHandler handler, void* context);
u8 register_msi_handler(IrqHandler handler,void* context);
bool unregister_msi_handler(u8 vector,IrqHandler handler,void* context);

bool unregister_irq_handler(u8 irq);
bool unregister_irq_handler(u8 irq, IrqHandler handler, void* context);
}
