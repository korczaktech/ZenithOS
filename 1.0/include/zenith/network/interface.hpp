#pragma once
#include <zenith/network/stack.hpp>
namespace zenith::network::interface {
enum class Status : u8 { Success, NotInitialized, InvalidArgument, NoFrame, DeviceError, Unsupported };
struct Statistics { u64 frames_received; u64 frames_sent; u64 frames_dropped; u64 arp_replies; u64 icmp_replies; u64 udp_datagrams_received; u64 udp_datagrams_sent; u64 dhcp_offers; u64 dhcp_acks; };
enum class DhcpState : u8 { Disabled, DiscoverSent, RequestSent, Bound, Failed };
using UdpHandler = void (*)(u32 source_ipv4, u16 source_port, const u8* payload, u16 payload_size, void* context);
bool initialize(u32 ipv4_address);
bool ready();
Status poll(u32 budget, u32* processed);
u32 ipv4_address();
MacAddress mac_address();
Statistics statistics();
Status bind_udp(u16 port, UdpHandler handler, void* context);
Status send_udp(u32 destination_ipv4, const MacAddress& destination_mac,
                u16 source_port, u16 destination_port, const void* payload, u16 payload_size);
Status dhcp_start();
DhcpState dhcp_state();
}
