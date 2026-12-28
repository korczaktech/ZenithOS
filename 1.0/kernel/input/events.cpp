#include <zenith/input/events.hpp>
#include <zenith/kernel/spinlock.hpp>

namespace zenith::input::events {
namespace {
using zenith::kernel::synchronization::LockGuard;
using zenith::kernel::synchronization::Spinlock;
abi::Event queue[abi::kMaximumQueuedEvents]{};
u32 head = 0;
u32 count = 0;
u64 next_sequence = 1;
u64 focused_process = 0;
bool ready = false;
Spinlock lock;
}

bool initialize() {
    LockGuard guard(lock);
    if (ready) return false;
    head = 0;
    count = 0;
    next_sequence = 1;
    focused_process = 0;
    for (auto& event : queue) event = {};
    ready = true;
    return true;
}

bool is_initialized() { return ready; }

Status publish(const abi::Event& event) {
    if (!ready) (void)initialize();
    if (event.size != sizeof(abi::Event) || event.version != abi::kEventVersion ||
        event.type < static_cast<u32>(abi::EventType::PointerDown) ||
        event.type > static_cast<u32>(abi::EventType::TextInput))
        return Status::InvalidArgument;
    LockGuard guard(lock);
    if (!ready) return Status::NotInitialized;
    if (count == abi::kMaximumQueuedEvents) return Status::QueueFull;
    abi::Event stored = event;
    stored.sequence = next_sequence++;
    queue[(head + count) % abi::kMaximumQueuedEvents] = stored;
    ++count;
    return Status::Success;
}

Status poll(u64 process_id, abi::Event& output) {
    if (!process_id) return Status::InvalidArgument;
    if (!ready) return Status::NotInitialized;
    LockGuard guard(lock);
    if (!focused_process) focused_process = process_id;
    if (focused_process != process_id) return Status::PermissionDenied;
    if (!count) return Status::WouldBlock;
    output = queue[head];
    queue[head] = {};
    head = (head + 1U) % abi::kMaximumQueuedEvents;
    --count;
    return Status::Success;
}

Status set_focus(u64 process_id) {
    if (!process_id) return Status::InvalidArgument;
    if (!ready) (void)initialize();
    LockGuard guard(lock);
    focused_process = process_id;
    return Status::Success;
}

void clear_focus(u64 process_id) {
    if (!ready || !process_id) return;
    LockGuard guard(lock);
    if (focused_process == process_id) focused_process = 0;
}
}
