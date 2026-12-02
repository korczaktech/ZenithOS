#pragma once

#include <zenith/types.hpp>

namespace zenith::arch::x86_64 {

extern "C" void zenith_interrupts_initialize();
extern "C" int zenith_interrupt_self_test();
extern "C" u64 zenith_interrupt_timer_ticks();
extern "C" void zenith_arch_set_kernel_stack(u64 stack_top);
extern "C" bool zenith_arch_user_mode_ready();

}
