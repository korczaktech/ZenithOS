#pragma once
#include <zenith/network/stack.hpp>
namespace zenith::network::interface {
enum class Status : u8 { Success, NotInitialized, InvalidArgument, NoFrame, DeviceError, Unsupported };
struct Statistics { u64 frames_received; u64 frames_sent; u64 frames_dropped; u64 arp_replies; u64 icmp_replies; };
bool initialize(u32 ipv4_address);
bool ready();
Status poll(u32 budget, u32* processed);
u32 ipv4_address();
MacAddress mac_address();
Statistics statistics();
}
