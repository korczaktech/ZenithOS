#pragma once
#include <zenith/arch/x86_64/context.hpp>
#include <zenith/types.hpp>
namespace zenith::syscall {
inline constexpr u64 kInterruptVector=0x80;
inline constexpr u16 kAbiMajor=1,kAbiMinor=1;
inline constexpr u64 kAbiVersion=(static_cast<u64>(kAbiMajor)<<16)|kAbiMinor;
enum class Number:u64 { GetThreadId=0,GetUptimeTicks=1,Yield=2,GetAbiVersion=3, Exit=4, GetProcessId=5 };
enum class Error:i64 { Success=0,InvalidNumber=-1,NotInitialized=-2,PermissionDenied=-3,InvalidState=-4 };
struct Statistics {u64 calls;u64 denied;u64 invalid;};
bool initialize();bool is_initialized();
void dispatch(arch::x86_64::InterruptFrame* frame);
Statistics statistics();
}
