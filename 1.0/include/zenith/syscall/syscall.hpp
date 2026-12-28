#pragma once
#include <zenith/arch/x86_64/context.hpp>
#include <zenith/types.hpp>
namespace zenith::syscall {
inline constexpr u64 kInterruptVector=0x80;
inline constexpr u16 kAbiMajor=1,kAbiMinor=5;
inline constexpr u64 kAbiVersion=(static_cast<u64>(kAbiMajor)<<16)|kAbiMinor;
enum class Number:u64 { GetThreadId=0,GetUptimeTicks=1,Yield=2,GetAbiVersion=3, Exit=4, GetProcessId=5, SocketOpen=6, SocketBind=7, SocketListen=8, SocketAccept=9, SocketConnect=10, SocketSend=11, SocketReceive=12, SocketClose=13, SocketShutdownWrite=14, GraphicsPresent=15, GraphicsGetInfo=16, InputPoll=17 };
enum class Error:i64 { Success=0,InvalidNumber=-1,NotInitialized=-2,PermissionDenied=-3,InvalidState=-4, WouldBlock=-5, InvalidArgument=-6, OutOfResources=-7, Unsupported=-8 };
struct Statistics {u64 calls;u64 denied;u64 invalid;};
bool initialize();bool is_initialized();
void dispatch(arch::x86_64::InterruptFrame* frame);
Statistics statistics();
}
