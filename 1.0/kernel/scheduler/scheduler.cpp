#include <zenith/kernel/scheduler.hpp>
#include <zenith/kernel/spinlock.hpp>
#include <zenith/arch/x86_64/registers.hpp>
#include <zenith/mm/virtual.hpp>
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
extern "C" void zenith_arch_set_kernel_stack(zenith::u64 stack_top);
extern "C" void zenith_process_on_thread_scheduled(zenith::u64 thread_id);
extern "C" void zenith_process_on_thread_descheduled(zenith::u64 thread_id);
#endif
namespace zenith::kernel::scheduler {
namespace {
struct Thread {
    u64 id;
    ThreadState state;
    ThreadEntry entry;
    void* argument;
    arch::x86_64::InterruptFrame* frame;
    u64 context_switches;
    u64 address_space_root;
    u64 kernel_stack_top;
    bool user_mode;
};
alignas(16) u8 kernel_stacks[kMaximumThreads][kKernelStackSize];
Thread threads[kMaximumThreads]{};
u64 current_index = 0;
u64 next_id = 1;
u64 created_count = 0;
u64 completed_count = 0;
bool initialized = false;
bool started = false;
u64 kernel_root = 0;
synchronization::Spinlock scheduler_lock;
u64 next_ready_thread(u64 after) {
    for (u64 offset = 1; offset <= kMaximumThreads; ++offset) {
        const u64 index = (after + offset) % kMaximumThreads;
        if (threads[index].state == ThreadState::Ready) return index;
    }
    return kMaximumThreads;
}
[[noreturn]] void thread_bootstrap() {
    ThreadEntry entry = threads[current_index].entry;
    void* argument = threads[current_index].argument;
    if (entry) entry(argument);
    exit_current();
}
}
bool initialize() {
    synchronization::LockGuard guard(scheduler_lock);
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    arch::x86_64::disable_interrupts();
#endif
    if (initialized) return false;
    for (u64 i = 0; i < kMaximumThreads; ++i) {
        threads[i] = {};
        threads[i].state = ThreadState::Unused;
    }
    threads[0].id = next_id++;
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    kernel_root = arch::x86_64::read_cr3() & 0x000FFFFFFFFFF000ULL;
#else
    kernel_root = 0;
#endif
    threads[0].address_space_root = kernel_root;
    threads[0].kernel_stack_top = reinterpret_cast<u64>(&kernel_stacks[0][kKernelStackSize]);
    threads[0].state = ThreadState::Running;
    current_index = 0;
    created_count = 0;
    completed_count = 0;
    started = false;
    initialized = true;
    return true;
}
u64 create_thread(ThreadEntry entry, void* argument) {
    synchronization::LockGuard guard(scheduler_lock);
    if (!initialized || started || !entry) return 0;
    u64 index = kMaximumThreads;
    for (u64 i = 1; i < kMaximumThreads; ++i) {
        if (threads[i].state == ThreadState::Unused) { index = i; break; }
    }
    if (index == kMaximumThreads) return 0;
    auto* stack_end = &kernel_stacks[index][kKernelStackSize];
    auto* frame = reinterpret_cast<arch::x86_64::InterruptFrame*>(
        reinterpret_cast<u64>(stack_end) - sizeof(arch::x86_64::InterruptFrame));
    *frame = {};
    frame->vector = 48;
    frame->rip = reinterpret_cast<u64>(&thread_bootstrap);
    frame->cs = 0x08;
    frame->rflags = 0x202;
    frame->rsp = reinterpret_cast<u64>(stack_end) - 8;
    frame->ss = arch::x86_64::read_ss();
    threads[index] = {next_id++, ThreadState::Ready, entry, argument, frame, 0,
                      kernel_root, reinterpret_cast<u64>(stack_end), false};
    ++created_count;
    return threads[index].id;
}
u64 create_user_thread(u64 entry_point, u64 user_stack, u64 address_space_root) {
    synchronization::LockGuard guard(scheduler_lock);
    if (!initialized || started || !entry_point || !user_stack ||
        !address_space_root || (user_stack & 0xFULL)) return 0;
    u64 index = kMaximumThreads;
    for (u64 i = 1; i < kMaximumThreads; ++i) {
        if (threads[i].state == ThreadState::Unused) { index = i; break; }
    }
    if (index == kMaximumThreads) return 0;
    auto* stack_end = &kernel_stacks[index][kKernelStackSize];
    auto* frame = reinterpret_cast<arch::x86_64::InterruptFrame*>(
        reinterpret_cast<u64>(stack_end) - sizeof(arch::x86_64::InterruptFrame));
    *frame = {};
    frame->vector = 48;
    frame->rip = entry_point;
    frame->cs = 0x1B;
    frame->rflags = 0x202;
    frame->rsp = user_stack;
    frame->ss = 0x23;
    threads[index] = {next_id++, ThreadState::Ready, nullptr, nullptr, frame, 0,
                      address_space_root, reinterpret_cast<u64>(stack_end), true};
    ++created_count;
    return threads[index].id;
}
bool start() {
    {
        synchronization::LockGuard guard(scheduler_lock);
        if (!initialized || started || created_count == 0) return false;
        started = true;
    }
#if defined(ZENITH_SCHEDULER_HOST_TEST)
    return true;
#else
    for (;;) {
        {
            synchronization::LockGuard guard(scheduler_lock);
            if (completed_count >= created_count) break;
        }
        yield();
        asm volatile("sti; hlt" ::: "memory");
    }
    arch::x86_64::disable_interrupts();
    {
        synchronization::LockGuard guard(scheduler_lock);
        started = false;
    }
    return true;
#endif
}
void yield() {
    bool active = false;
    { synchronization::LockGuard guard(scheduler_lock); active = started; }
    if (!active) return;
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    asm volatile("int $0x30" ::: "memory");
#endif
}
[[noreturn]] void exit_current() {
    {
        synchronization::LockGuard guard(scheduler_lock);
        if (!started || current_index == 0) arch::x86_64::halt_forever();
        threads[current_index].state = ThreadState::Terminated;
        ++completed_count;
    }
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    arch::x86_64::disable_interrupts();
#endif
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    asm volatile("int $0x30" ::: "memory");
#endif
    arch::x86_64::halt_forever();
}
arch::x86_64::InterruptFrame* on_interrupt(arch::x86_64::InterruptFrame* frame) {
    synchronization::LockGuard guard(scheduler_lock);
    if (!initialized || !started || !frame) return frame;
    threads[current_index].frame = frame;
    if (threads[current_index].state == ThreadState::Running) {
        threads[current_index].state = ThreadState::Ready;
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
        zenith_process_on_thread_descheduled(threads[current_index].id);
#endif
    }
    const u64 next = next_ready_thread(current_index);
    if (next == kMaximumThreads) {
        if (threads[current_index].state == ThreadState::Ready)
            threads[current_index].state = ThreadState::Running;
        return frame;
    }
    current_index = next;
    threads[current_index].state = ThreadState::Running;
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    if (threads[current_index].address_space_root &&
        (arch::x86_64::read_cr3() & 0x000FFFFFFFFFF000ULL) !=
            threads[current_index].address_space_root)
        arch::x86_64::write_cr3(threads[current_index].address_space_root);
    if (threads[current_index].kernel_stack_top)
        zenith_arch_set_kernel_stack(threads[current_index].kernel_stack_top);
    zenith_process_on_thread_scheduled(threads[current_index].id);
#endif
    ++threads[current_index].context_switches;
    return threads[current_index].frame;
}
ThreadInfo current_thread() {
    synchronization::LockGuard guard(scheduler_lock);
    if (!initialized) return {};
    const auto& thread = threads[current_index];
    return {thread.id, thread.state, thread.context_switches, true};
}
u64 created_threads() { synchronization::LockGuard guard(scheduler_lock); return created_count; }
u64 completed_threads() { synchronization::LockGuard guard(scheduler_lock); return completed_count; }
bool is_initialized() { synchronization::LockGuard guard(scheduler_lock); return initialized; }
}
