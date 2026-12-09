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
    set_test_cpu_id(1);
    const auto third_id = create_thread(empty_thread);
    const auto fourth_id = create_thread(empty_thread);
    const auto user_id = create_user_thread(0x400000,0x800000,0x1000);
    ok &= expect(user_id!=0&&set_thread_affinity(user_id,1),
                 "ready user process thread can be assigned to another CPU");
    set_test_cpu_id(0);
    ok &= expect(first_id != 0 && second_id != 0 && third_id != 0 && fourth_id != 0 &&
                 first_id != second_id && second_id != third_id && third_id != fourth_id,
                 "thread IDs are unique");
    ok &= expect(create_thread(nullptr) == 0, "null entry is rejected");
    ok &= expect(created_threads() == 5, "created thread count");
    ok &= expect(start(), "scheduler host test starts");
    ok &= expect(create_thread(empty_thread) == 0, "thread creation is rejected after scheduling starts");
    ok &= expect(created_threads() == 4, "thread count remains stable after start");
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
    ok &= expect(set_thread_affinity(second_id,1),
                 "ready kernel thread can migrate to an explicitly selected CPU");
    ok &= expect(!set_thread_affinity(first_id,1),
                 "running thread cannot be migrated underneath its active context");
    ok &= expect(!set_thread_affinity(second_id,256),
                 "invalid APIC affinity is rejected");
    set_test_cpu_id(1);
    InterruptFrame ap_idle_frame{};
    auto* third_frame = on_interrupt(&ap_idle_frame);
    ok &= expect(third_frame && third_frame != &ap_idle_frame,
                 "secondary CPU receives an independent ready thread");
    ok &= expect(current_thread().id == third_id && current_thread().state == ThreadState::Running,
                 "secondary CPU owns its selected thread context");
    auto* fourth_frame = on_interrupt(third_frame);
    ok &= expect(fourth_frame && fourth_frame != third_frame &&
                 current_thread().id == fourth_id,
                 "secondary CPU round robin uses its own current index");
    auto* user_frame = on_interrupt(fourth_frame);
    ok &= expect(user_frame&&current_thread().id==user_id&&user_frame->cs==0x1B&&user_frame->ss==0x23,
                 "user process context is scheduled on its selected secondary CPU");
    auto* migrated_second = on_interrupt(user_frame);
    ok &= expect(migrated_second && current_thread().id == second_id,
                 "migrated ready kernel thread is dispatched after user context");
    auto* resumed_third = on_interrupt(migrated_second);
    ok &= expect(resumed_third && current_thread().id == third_id,
                 "secondary CPU preserves its existing queue after migration");
    set_test_cpu_id(0);
    ok &= expect(current_thread().id == first_id,
                 "bootstrap CPU context remains independent from secondary CPU");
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
