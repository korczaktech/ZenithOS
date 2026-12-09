#pragma once
#include <zenith/types.hpp>
namespace zenith::user {
inline constexpr u64 kAbiVersion = 0x00010002ULL;
enum class Syscall : u64 {
    GetThreadId = 0,
    GetUptimeTicks = 1,
    Yield = 2,
    GetAbiVersion = 3,
    Exit = 4,
    GetProcessId = 5,
    SocketShutdownWrite = 14
};
inline u64 invoke(Syscall number, u64 argument0 = 0) {
    u64 result = static_cast<u64>(number);
    asm volatile("int $0x80" : "+a"(result) : "D"(argument0) : "rcx", "r11", "memory");
    return result;
}
inline u64 thread_id() { return invoke(Syscall::GetThreadId); }
inline u64 uptime_ticks() { return invoke(Syscall::GetUptimeTicks); }
inline u64 yield() { return invoke(Syscall::Yield); }
inline u64 abi_version() { return invoke(Syscall::GetAbiVersion); }
inline u64 process_id() { return invoke(Syscall::GetProcessId); }
inline u64 socket_shutdown_write(u32 handle) {
    u64 result=static_cast<u64>(Syscall::SocketShutdownWrite);
    asm volatile("int $0x80" : "+a"(result) : "D"(static_cast<u64>(handle)) : "rcx","r11","memory");
    return result;
}
[[noreturn]] inline void exit(i64 status) {
    (void)invoke(Syscall::Exit, static_cast<u64>(status));
    for (;;) asm volatile("pause" ::: "memory");
}
}
