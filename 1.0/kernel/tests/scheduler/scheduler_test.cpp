#include <zenith/kernel/scheduler.hpp>
#include <zenith/kernel/spinlock.hpp>
#include <cstdio>
using zenith::arch::x86_64::InterruptFrame;
using namespace zenith::kernel::scheduler;
namespace {
void empty_thread(void*) {}
bool expect(bool value, const char* message) {
    if (!value) std::fprintf(stderr, "FAIL: %s\n", message);
    return value;
}
}
int main() {
    bool ok = true;
    ok &= expect(initialize(), "scheduler initializes once");
    ok &= expect(!initialize(), "scheduler rejects duplicate initialization");
    const auto first_id = create_thread(empty_thread);
    const auto second_id = create_thread(empty_thread);
    ok &= expect(first_id != 0 && second_id != 0 && first_id != second_id, "thread IDs are unique");
    ok &= expect(create_thread(nullptr) == 0, "null entry is rejected");
    ok &= expect(created_threads() == 2, "created thread count");
    ok &= expect(start(), "scheduler host test starts");
    ok &= expect(create_thread(empty_thread) == 0, "thread creation is rejected after scheduling starts");
    ok &= expect(created_threads() == 2, "thread count remains stable after start");
    InterruptFrame boot_frame{};
    auto* first_frame = on_interrupt(&boot_frame);
    ok &= expect(first_frame && first_frame != &boot_frame, "boot context switches to first ready thread");
    ok &= expect(first_frame && (first_frame->rsp & 0xFULL) == 8, "initial thread stack follows SysV alignment");
    ok &= expect(first_frame && first_frame->ss != 0, "initial thread preserves SS selector");
    auto first = current_thread();
    ok &= expect(first.id == first_id && first.state == ThreadState::Running, "first thread becomes running");
    auto* second_frame = on_interrupt(first_frame);
    ok &= expect(second_frame && second_frame != first_frame, "round robin selects second thread");
    auto second = current_thread();
    ok &= expect(second.id == second_id && second.state == ThreadState::Running, "second thread becomes running");
    auto* resumed_boot = on_interrupt(second_frame);
    ok &= expect(resumed_boot == &boot_frame, "round robin returns to boot thread");
    ok &= expect(current_thread().id == 1, "boot thread is current");
    auto* resumed_first = on_interrupt(resumed_boot);
    ok &= expect(resumed_first == first_frame, "round robin can resume a saved context");
    ok &= expect(current_thread().context_switches > 0, "context switch counter increments");
    zenith::kernel::synchronization::Spinlock lock;
    const auto flags = lock.lock();
    ok &= expect(lock.is_locked(), "spinlock enters locked state");
    zenith::u64 nested_flags = 0;
    ok &= expect(!lock.try_lock(&nested_flags), "spinlock rejects recursive acquisition");
    lock.unlock(flags);
    ok &= expect(!lock.is_locked(), "spinlock releases");
    {
        zenith::kernel::synchronization::LockGuard guard(lock);
        ok &= expect(lock.is_locked(), "lock guard acquires");
    }
    ok &= expect(!lock.is_locked(), "lock guard releases");
    if (!ok) return 1;
    std::puts("PASS: scheduler round-robin contexts and IRQ-safe spinlock");
    return 0;
}
