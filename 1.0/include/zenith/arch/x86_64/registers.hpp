#pragma once
#include <zenith/types.hpp>
namespace zenith::arch::x86_64 {
[[gnu::always_inline]] inline u16 read_ss(){u16 v;asm volatile("mov %%ss,%0":"=r"(v));return v;}
[[gnu::always_inline]] inline u64 read_rflags(){u64 v;asm volatile("pushfq; popq %0":"=r"(v)::"memory");return v;}
[[gnu::always_inline]] inline u64 read_cr0(){u64 v;asm volatile("mov %%cr0,%0":"=r"(v));return v;}
[[gnu::always_inline]] inline u64 read_cr2(){u64 v;asm volatile("mov %%cr2,%0":"=r"(v));return v;}
[[gnu::always_inline]] inline u64 read_cr3(){u64 v;asm volatile("mov %%cr3,%0":"=r"(v));return v;}
[[gnu::always_inline]] inline u64 read_cr4(){u64 v;asm volatile("mov %%cr4,%0":"=r"(v));return v;}
[[gnu::always_inline]] inline void write_cr3(u64 v){asm volatile("mov %0,%%cr3"::"r"(v):"memory");}
[[gnu::always_inline]] inline void invalidate_page(const void* p){asm volatile("invlpg (%0)"::"r"(p):"memory");}
[[gnu::always_inline]] inline void disable_interrupts(){asm volatile("cli":::"memory");}
[[gnu::always_inline]] inline void enable_interrupts(){asm volatile("sti":::"memory");}
[[gnu::always_inline,noreturn]] inline void halt_forever(){for(;;)asm volatile("cli; hlt":::"memory");}
}