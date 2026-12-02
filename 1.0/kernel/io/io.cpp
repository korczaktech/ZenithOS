#include <zenith/io/io.hpp>
#include <zenith/kernel/spinlock.hpp>
#include <zenith/security/security.hpp>

namespace zenith::io {
namespace {
struct DeviceSlot { Device device{}; bool used = false; };
struct HandleSlot { Handle id = 0; u32 device_index = 0; u32 flags = 0; u32 active = 0; u64 principal_id = 0; bool used = false; };
DeviceSlot devices[kMaximumDevices]{};
HandleSlot handles[kMaximumHandles]{};
kernel::synchronization::Spinlock lock;
u64 next_handle = 1;
u64 total_read = 0, total_written = 0, failed = 0;

u64 length(const char* text) {
    if (!text) return 0;
    u64 n = 0;
    while (n <= kMaximumNameLength && text[n]) ++n;
    return n;
}
bool equal(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b && *a == *b) { ++a; ++b; }
    return *a == *b;
}
i32 find_device(const char* name) {
    for (u32 i = 0; i < kMaximumDevices; ++i)
        if (devices[i].used && equal(devices[i].device.name, name)) return static_cast<i32>(i);
    return -1;
}
i32 find_handle(Handle id) {
    if (!id) return -1;
    for (u32 i = 0; i < kMaximumHandles; ++i)
        if (handles[i].used && handles[i].id == id) return static_cast<i32>(i);
    return -1;
}
bool valid_ops(const Device& d) {
    if (!d.name || length(d.name) == 0 || length(d.name) > kMaximumNameLength) return false;
    if (!d.capabilities || (d.capabilities & ~(CanRead|CanWrite|CanControl|CanPoll))) return false;
    if (!security::validate_descriptor(d.access)) return false;
    if ((d.capabilities & CanRead) && !d.operations.read) return false;
    if ((d.capabilities & CanWrite) && !d.operations.write) return false;
    if ((d.capabilities & CanControl) && !d.operations.control) return false;
    if ((d.capabilities & CanPoll) && !d.operations.poll) return false;
    return true;
}
struct Pinned { void* context; DeviceOps operations; u32 flags; u32 capabilities; };
Status pin(Handle id, u32 required, Pinned* out) {
    if (!out) return Status::InvalidArgument;
    kernel::synchronization::LockGuard guard(lock);
    const i32 index = find_handle(id);
    if (index < 0) return Status::NotOpen;
    auto& h = handles[index];
    if ((h.flags & required) != required) return Status::PermissionDenied;
    const auto& d = devices[h.device_index].device;
    u32 rights = 0;
    if (required & Read) rights |= security::Read;
    if (required & Write) rights |= security::Write;
    if (required & ControlAccess) rights |= security::Control;
    if (rights && !security::check_access(h.principal_id, d.access, rights)) return Status::PermissionDenied;
    if ((required & Read) && !(d.capabilities & CanRead)) return Status::PermissionDenied;
    if ((required & Write) && !(d.capabilities & CanWrite)) return Status::PermissionDenied;
    ++h.active;
    *out = {d.context, d.operations, h.flags, d.capabilities};
    return Status::Success;
}
void unpin(Handle id, Status result, u64 transferred, bool reading) {
    kernel::synchronization::LockGuard guard(lock);
    const i32 index = find_handle(id);
    if (index >= 0 && handles[index].active) --handles[index].active;
    if (result == Status::Success) {
        if (reading) total_read += transferred; else total_written += transferred;
    } else ++failed;
}
IoResult invoke_io(Handle id, void* buffer, u64 size, bool reading) {
    if (size && !buffer) return {Status::InvalidArgument, 0};
    Pinned p{};
    const Status pinned = pin(id, reading ? Read : Write, &p);
    if (pinned != Status::Success) return {pinned, 0};
    if (size == 0) { unpin(id, Status::Success, 0, reading); return {Status::Success, 0}; }
    u64 transferred = 0;
    const Status status = reading
        ? p.operations.read(p.context, p.flags, buffer, size, &transferred)
        : p.operations.write(p.context, p.flags, buffer, size, &transferred);
    if (transferred > size || (status != Status::Success && transferred != 0)) {
        unpin(id, Status::DeviceError, 0, reading);
        return {Status::DeviceError, 0};
    }
    unpin(id, status, transferred, reading);
    return {status, transferred};
}
}

bool initialize() {
    kernel::synchronization::LockGuard guard(lock);
    for (auto& d : devices) d = {};
    for (auto& h : handles) h = {};
    next_handle = 1; total_read = total_written = failed = 0;
    return true;
}
Status register_device(const Device& device) {
    if (!valid_ops(device)) return Status::InvalidArgument;
    kernel::synchronization::LockGuard guard(lock);
    if (find_device(device.name) >= 0) return Status::AlreadyExists;
    for (u32 i = 0; i < kMaximumDevices; ++i) {
        if (!devices[i].used) { devices[i] = {device, true}; return Status::Success; }
    }
    return Status::OutOfResources;
}
Status unregister_device(const char* name) {
    if (!name || length(name) == 0 || length(name) > kMaximumNameLength) return Status::InvalidArgument;
    kernel::synchronization::LockGuard guard(lock);
    const i32 index = find_device(name);
    if (index < 0) return Status::NotFound;
    for (const auto& h : handles)
        if (h.used && h.device_index == static_cast<u32>(index)) return Status::Busy;
    devices[index] = {};
    return Status::Success;
}
Status open(const char* name, u32 flags, Handle* output) {
    return open_as(security::kKernelPrincipal, name, flags, output);
}
Status open_as(u64 principal_id, const char* name, u32 flags, Handle* output) {
    constexpr u32 allowed_flags = Read | Write | NonBlocking | ControlAccess;
    if (!principal_id || !name || !output || (flags & ~allowed_flags) ||
        !(flags & (Read | Write | ControlAccess)) ||
        length(name) == 0 || length(name) > kMaximumNameLength) return Status::InvalidArgument;
    kernel::synchronization::LockGuard guard(lock);
    const i32 device_index = find_device(name);
    if (device_index < 0) return Status::NotFound;
    const auto& device = devices[device_index].device;
    const u32 requested = flags & (Read | Write | ControlAccess);
    if ((requested & Read) && !(device.capabilities & CanRead)) return Status::PermissionDenied;
    if ((requested & Write) && !(device.capabilities & CanWrite)) return Status::PermissionDenied;
    if ((requested & ControlAccess) && !(device.capabilities & CanControl)) return Status::PermissionDenied;
    u32 rights = 0;
    if (requested & Read) rights |= security::Read;
    if (requested & Write) rights |= security::Write;
    if (requested & ControlAccess) rights |= security::Control;
    if (!security::check_access(principal_id, device.access, rights)) return Status::PermissionDenied;
    for (u32 i = 0; i < kMaximumHandles; ++i) {
        if (!handles[i].used) {
            if (!next_handle) return Status::OutOfResources;
            handles[i] = {next_handle++, static_cast<u32>(device_index), flags, 0, principal_id, true};
            *output = handles[i].id;
            return Status::Success;
        }
    }
    return Status::OutOfResources;
}
Status close(Handle id) {
    kernel::synchronization::LockGuard guard(lock);
    const i32 index = find_handle(id);
    if (index < 0) return Status::NotOpen;
    if (handles[index].active) return Status::Busy;
    handles[index] = {};
    return Status::Success;
}
IoResult read(Handle id, void* buffer, u64 size) { return invoke_io(id, buffer, size, true); }
IoResult write(Handle id, const void* buffer, u64 size) {
    return invoke_io(id, const_cast<void*>(buffer), size, false);
}
Status control(Handle id, u64 request, void* argument) {
    Pinned p{};
    const Status pinned = pin(id, ControlAccess, &p);
    if (pinned != Status::Success) return pinned;
    if (!(p.capabilities & CanControl) || !p.operations.control) {
        unpin(id, Status::Unsupported, 0, false); return Status::Unsupported;
    }
    const Status result = p.operations.control(p.context, request, argument);
    unpin(id, result, 0, false);
    return result;
}
Status poll(Handle id, u32 requested, u32* ready) {
    if (!ready || !requested || (requested & ~(Readable|Writable|Hangup|Error))) return Status::InvalidArgument;
    *ready = 0;
    Pinned p{};
    const u32 required = ((requested & Readable) ? Read : 0U) |
                         ((requested & Writable) ? Write : 0U);
    const Status pinned = pin(id, required, &p);
    if (pinned != Status::Success) return pinned;
    if (!(p.capabilities & CanPoll) || !p.operations.poll) {
        unpin(id, Status::Unsupported, 0, false); return Status::Unsupported;
    }
    const Status result = p.operations.poll(p.context, requested, ready);
    if (*ready & ~requested) { *ready = 0; unpin(id, Status::DeviceError, 0, false); return Status::DeviceError; }
    unpin(id, result, 0, false);
    return result;
}
bool validate() {
    kernel::synchronization::LockGuard guard(lock);
    u32 count = 0;
    for (u32 i = 0; i < kMaximumDevices; ++i) if (devices[i].used) {
        ++count;
        if (!valid_ops(devices[i].device)) return false;
        for (u32 j = i + 1; j < kMaximumDevices; ++j)
            if (devices[j].used && equal(devices[i].device.name, devices[j].device.name)) return false;
    }
    u32 active_handles = 0;
    for (const auto& h : handles) if (h.used) {
        ++active_handles;
        if (!h.id || h.device_index >= kMaximumDevices || !devices[h.device_index].used ||
            !(h.flags & (Read|Write|ControlAccess)) || (h.flags & ~(Read|Write|NonBlocking|ControlAccess)) || !h.principal_id) return false;
    }
    (void)count; (void)active_handles;
    return true;
}
Statistics statistics() {
    kernel::synchronization::LockGuard guard(lock);
    Statistics s{};
    for (const auto& d : devices) if (d.used) ++s.devices;
    for (const auto& h : handles) if (h.used) { ++s.open_handles; s.active_operations += h.active; }
    s.bytes_read = total_read; s.bytes_written = total_written; s.failed_operations = failed;
    return s;
}
}
