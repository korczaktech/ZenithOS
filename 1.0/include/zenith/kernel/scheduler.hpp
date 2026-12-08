#pragma once
#include <zenith/arch/x86_64/context.hpp>
#include <zenith/types.hpp>
namespace zenith::kernel::scheduler {
inline constexpr u64 kMaximumThreads = 16;
inline constexpr u64 kKernelStackSize = 16 * 1024;
inline constexpr u32 kAnyCpu = 0xFFFFFFFFU;
enum class ThreadState : u8 { Unused, Ready, Running, Terminated };
using ThreadEntry = void (*)(void*);
struct ThreadInfo { u64 id; ThreadState state; u64 context_switches; bool valid; };
bool initialize();
u64 create_thread(ThreadEntry entry, void* argument = nullptr);
u64 create_user_thread(u64 entry_point, u64 user_stack, u64 address_space_root);
bool set_thread_affinity(u64 thread_id, u32 apic_id);
bool start();
void yield();
[[noreturn]] void exit_current();
arch::x86_64::InterruptFrame* on_interrupt(arch::x86_64::InterruptFrame* frame);
ThreadInfo current_thread();
u64 created_threads();
u64 completed_threads();
bool is_initialized();
#if defined(ZENITH_SCHEDULER_HOST_TEST)
void set_test_cpu_id(u32 apic_id);
#endif
}
