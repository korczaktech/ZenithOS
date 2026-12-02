#include <zenith/kernel/scheduler.hpp>
#include <zenith/arch/x86_64/registers.hpp>
namespace zenith::kernel::scheduler {
namespace {
struct Thread {
    u64 id;
    ThreadState state;
    ThreadEntry entry;
    void* argument;
    arch::x86_64::InterruptFrame* frame;
    u64 context_switches;
};
alignas(16) u8 kernel_stacks[kMaximumThreads][kKernelStackSize];
Thread threads[kMaximumThreads]{};
u64 current_index = 0;
u64 next_id = 1;
u64 created_count = 0;
u64 completed_count = 0;
bool initialized = false;
bool started = false;
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
u64 trace_events = 0;
void trace(char value) {
    asm volatile("outb %0,%1" :: "a"(value), "Nd"(static_cast<u16>(0xE9)));
}
#else
void trace(char) {}
#endif
u64 next_ready_thread(u64 after) {
    for (u64 offset = 1; offset <= kMaximumThreads; ++offset) {
        const u64 index = (after + offset) % kMaximumThreads;
        if (threads[index].state == ThreadState::Ready) return index;
    }
    return kMaximumThreads;
}
[[noreturn]] void thread_bootstrap() {
    trace('B');
    ThreadEntry entry = threads[current_index].entry;
    void* argument = threads[current_index].argument;
    if (entry) entry(argument);
    trace('R');
    exit_current();
}
}
bool initialize() {
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    arch::x86_64::disable_interrupts();
#endif
    if (initialized) return false;
    for (u64 i = 0; i < kMaximumThreads; ++i) {
        threads[i] = {};
        threads[i].state = ThreadState::Unused;
    }
    threads[0].id = next_id++;
    threads[0].state = ThreadState::Running;
    current_index = 0;
    created_count = 0;
    completed_count = 0;
    started = false;
    initialized = true;
    return true;
}
u64 create_thread(ThreadEntry entry, void* argument) {
    if (!initialized || started || !entry) return 0;
    u64 index = kMaximumThreads;
    for (u64 i = 1; i < kMaximumThreads; ++i) {
        if (threads[i].state == ThreadState::Unused) { index = i; break; }
    }
    if (index == kMaximumThreads) return 0;
    auto* stack_end = &kernel_stacks[index][kKernelStackSize];
    auto* frame = reinterpret_cast<arch::x86_64::InterruptFrame*>(
        reinterpret_cast<u64>(stack_end) - sizeof(arch::x86_64::InterruptFrame) - 8);
    *frame = {};
    frame->vector = 48;
    frame->rip = reinterpret_cast<u64>(&thread_bootstrap);
    frame->cs = 0x08;
    frame->rflags = 0x202;
    threads[index] = {next_id++, ThreadState::Ready, entry, argument, frame, 0};
    ++created_count;
    return threads[index].id;
}
bool start() {
    if (!initialized || started || created_count == 0) return false;
    started = true;
#if defined(ZENITH_SCHEDULER_HOST_TEST)
    return true;
#else
    while (completed_count < created_count) {
        yield();
        asm volatile("sti; hlt" ::: "memory");
    }
    arch::x86_64::disable_interrupts();
    started = false;
    return true;
#endif
}
void yield() {
    if (!started) return;
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    asm volatile("int $0x30" ::: "memory");
#endif
}
[[noreturn]] void exit_current() {
    if (!started || current_index == 0) arch::x86_64::halt_forever();
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    arch::x86_64::disable_interrupts();
#endif
    trace('X');
    threads[current_index].state = ThreadState::Terminated;
    ++completed_count;
#if !defined(ZENITH_SCHEDULER_HOST_TEST)
    asm volatile("int $0x30" ::: "memory");
#endif
    arch::x86_64::halt_forever();
}
arch::x86_64::InterruptFrame* on_interrupt(arch::x86_64::InterruptFrame* frame) {
    if (!initialized || !started || !frame) return frame;
    if (trace_events < 32) { trace('D'); ++trace_events; }
    threads[current_index].frame = frame;
    if (threads[current_index].state == ThreadState::Running)
        threads[current_index].state = ThreadState::Ready;
    const u64 next = next_ready_thread(current_index);
    if (next == kMaximumThreads) {
        if (threads[current_index].state == ThreadState::Ready)
            threads[current_index].state = ThreadState::Running;
        return frame;
    }
    current_index = next;
    if (trace_events < 32) trace('C');
    threads[current_index].state = ThreadState::Running;
    ++threads[current_index].context_switches;
    return threads[current_index].frame;
}
ThreadInfo current_thread() {
    if (!initialized) return {};
    const auto& thread = threads[current_index];
    return {thread.id, thread.state, thread.context_switches, true};
}
u64 created_threads() { return created_count; }
u64 completed_threads() { return completed_count; }
bool is_initialized() { return initialized; }
}
