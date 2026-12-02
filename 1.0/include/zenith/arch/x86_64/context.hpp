#pragma once
#include <zenith/types.hpp>
namespace zenith::arch::x86_64 {
struct InterruptFrame {
    u64 r15, r14, r13, r12, r11, r10, r9, r8;
    u64 rdi, rsi, rbp, rdx, rcx, rbx, rax;
    u64 vector, error_code, rip, cs, rflags, rsp, ss;
};
static_assert(sizeof(InterruptFrame) == 22 * sizeof(u64));
}
