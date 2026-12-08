#pragma once
#include <zenith/network/stack.hpp>
namespace zenith::network::interface {
enum class Status : u8 { Success, NotInitialized, InvalidArgument, NoFrame, DeviceError, Unsupported, Pending };
struct Statistics { u64 frames_received; u64 frames_sent; u64 frames_dropped; u64 arp_replies; u64 icmp_replies; u64 udp_datagrams_received; u64 udp_datagrams_sent; u64 dhcp_offers; u64 dhcp_acks; u64 tcp_segments_received; u64 tcp_segments_sent; u64 tcp_connections_accepted; u64 tcp_checksum_errors; u64 tcp_retransmissions; u64 tcp_timeouts; };
enum class DhcpState : u8 { Disabled, DiscoverSent, RequestSent, Bound, Failed };
using UdpHandler = void (*)(u32 source_ipv4, u16 source_port, const u8* payload, u16 payload_size, void* context);
using TcpHandler = void (*)(u16 local_port, u32 remote_ipv4, u16 remote_port, const u8* payload, u16 payload_size, void* context);
using TcpIpv6Handler = void (*)(u16 local_port, const u8 remote_ipv6[16], u16 remote_port, const u8* payload, u16 payload_size, void* context);
using UdpIpv6Handler = void (*)(const u8 source_ipv6[16], u16 source_port, const u8* payload, u16 payload_size, void* context);
bool initialize(u32 ipv4_address);
Status configure_ipv6(const u8 address[16]);
bool ipv6_ready();
bool ipv6_neighbor_mac(const u8 address[16], MacAddress* output);
Status bind_udp_ipv6(u16 port, UdpIpv6Handler handler, void* context);
Status send_udp_ipv6(const u8 destination_ipv6[16], const MacAddress& destination_mac,
                     u16 source_port, u16 destination_port, const void* payload, u16 payload_size);
Status resolve_ipv6_neighbor(const u8 destination_ipv6[16]);
Status send_udp_ipv6_auto(const u8 destination_ipv6[16], u16 source_port, u16 destination_port,
                          const void* payload, u16 payload_size);
bool ready();
Status poll(u32 budget, u32* processed);
u32 ipv4_address();
MacAddress mac_address();
Statistics statistics();
Status bind_udp(u16 port, UdpHandler handler, void* context);
Status send_udp(u32 destination_ipv4, const MacAddress& destination_mac,
                u16 source_port, u16 destination_port, const void* payload, u16 payload_size);
Status listen_tcp(u16 port, TcpHandler handler, void* context);
Status listen_tcp_ipv6(u16 port, TcpIpv6Handler handler, void* context);
Status send_tcp(u16 local_port, u32 remote_ipv4, u16 remote_port, const void* payload, u16 payload_size);
Status send_tcp_ipv6(u16 local_port, const u8 remote_ipv6[16], u16 remote_port, const void* payload, u16 payload_size);
u32 tcp_connection_count();
Status dhcp_start();
DhcpState dhcp_state();
}
