#pragma once

#include <zenith/types.hpp>
#include <zenith/security/security.hpp>

namespace zenith::io {

inline constexpr u32 kMaximumDevices = 16;
inline constexpr u32 kMaximumHandles = 32;
inline constexpr u32 kMaximumNameLength = 32;

enum class Status : u32 {
    Success, InvalidArgument, NotFound, AlreadyExists, OutOfResources,
    NotOpen, PermissionDenied, WouldBlock, Busy, DeviceError, Unsupported
};

enum OpenFlags : u32 { Read = 1U, Write = 2U, NonBlocking = 4U, ControlAccess = 8U };
enum Capability : u32 { CanRead = 1U, CanWrite = 2U, CanControl = 4U, CanPoll = 8U };
enum PollEvent : u32 { Readable = 1U, Writable = 2U, Hangup = 4U, Error = 8U };

struct DeviceOps {
    Status (*read)(void* context, u32 flags, void* buffer, u64 size, u64* transferred);
    Status (*write)(void* context, u32 flags, const void* buffer, u64 size, u64* transferred);
    Status (*control)(void* context, u64 request, void* argument);
    Status (*poll)(void* context, u32 requested, u32* ready);
};

struct Device {
    const char* name;
    void* context;
    DeviceOps operations;
    u32 capabilities;
    security::SecurityDescriptor access{security::kKernelPrincipal, 0,
        security::Read | security::Write | security::Control, 0, 0, 0};
};

using Handle = u64;

struct IoResult { Status status; u64 transferred; };
struct Statistics { u32 devices; u32 open_handles; u32 active_operations; u64 bytes_read; u64 bytes_written; u64 failed_operations; };

bool initialize();
Status register_device(const Device& device);
Status unregister_device(const char* name);
Status open(const char* name, u32 flags, Handle* handle);
Status open_as(u64 principal_id, const char* name, u32 flags, Handle* handle);
Status close(Handle handle);
IoResult read(Handle handle, void* buffer, u64 size);
IoResult write(Handle handle, const void* buffer, u64 size);
Status control(Handle handle, u64 request, void* argument);
Status poll(Handle handle, u32 requested, u32* ready);
bool validate();
Statistics statistics();

}
