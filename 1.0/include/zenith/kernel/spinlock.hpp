#pragma once
#include <zenith/arch/x86_64/registers.hpp>
#include <zenith/types.hpp>
namespace zenith::kernel::synchronization {
class Spinlock {
public:
    Spinlock() = default;
    Spinlock(const Spinlock&) = delete;
    Spinlock& operator=(const Spinlock&) = delete;
    u64 lock() {
        const u64 flags = save_and_disable_interrupts();
        while (__atomic_test_and_set(&locked_, __ATOMIC_ACQUIRE)) {
#if !defined(ZENITH_SYNCHRONIZATION_HOST_TEST)
            asm volatile("pause");
#endif
        }
        return flags;
    }
    bool try_lock(u64* saved_flags) {
        if (!saved_flags) return false;
        const u64 flags = save_and_disable_interrupts();
        if (__atomic_test_and_set(&locked_, __ATOMIC_ACQUIRE)) {
            restore_interrupts(flags);
            return false;
        }
        *saved_flags = flags;
        return true;
    }
    void unlock(u64 saved_flags) {
        __atomic_clear(&locked_, __ATOMIC_RELEASE);
        restore_interrupts(saved_flags);
    }
    bool is_locked() const { return __atomic_load_n(&locked_, __ATOMIC_RELAXED); }
private:
    static u64 save_and_disable_interrupts() {
#if defined(ZENITH_SYNCHRONIZATION_HOST_TEST)
        return 0;
#else
        const u64 flags = arch::x86_64::read_rflags();
        arch::x86_64::disable_interrupts();
        return flags;
#endif
    }
    static void restore_interrupts(u64 flags) {
#if !defined(ZENITH_SYNCHRONIZATION_HOST_TEST)
        if (flags & (1ULL << 9)) arch::x86_64::enable_interrupts();
#else
        (void)flags;
#endif
    }
    bool locked_ = false;
};
class LockGuard {
public:
    explicit LockGuard(Spinlock& lock) : lock_(lock), flags_(lock_.lock()) {}
    ~LockGuard() { lock_.unlock(flags_); }
    LockGuard(const LockGuard&) = delete;
    LockGuard& operator=(const LockGuard&) = delete;
private:
    Spinlock& lock_;
    u64 flags_;
};
}
