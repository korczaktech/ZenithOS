#pragma once
#include <zenith/network/stack.hpp>
namespace zenith::network::interface {
enum class Status : u8 { Success, NotInitialized, InvalidArgument, NoFrame, DeviceError, Unsupported, Pending };
struct Statistics { u64 frames_received; u64 frames_sent; u64 frames_dropped; u64 arp_replies; u64 icmp_replies; u64 udp_datagrams_received; u64 udp_datagrams_sent; u64 dhcp_offers; u64 dhcp_acks; u64 tcp_segments_received; u64 tcp_segments_sent; u64 tcp_connections_accepted; u64 tcp_checksum_errors; u64 tcp_retransmissions; u64 tcp_timeouts; };
enum class DhcpState : u8 { Disabled, DiscoverSent, RequestSent, Bound, Failed };
using UdpHandler = void (*)(u32 source_ipv4, u16 source_port, const u8* payload, u16 payload_size, void* context);
using TcpHandler = void (*)(u16 local_port, u32 remote_ipv4, u16 remote_port, const u8* payload, u16 payload_size, void* context);
using TcpAcceptHandler = void (*)(u16 local_port,u32 remote_ipv4,u16 remote_port,void* context);
using TcpConnectHandler = void (*)(u16 local_port,u32 remote_ipv4,u16 remote_port,void* context);
using TcpIpv6Handler = void (*)(u16 local_port, const u8 remote_ipv6[16], u16 remote_port, const u8* payload, u16 payload_size, void* context);
using TcpAcceptIpv6Handler = void (*)(u16 local_port,const u8 remote_ipv6[16],u16 remote_port,void* context);
using TcpConnectIpv6Handler = void (*)(u16 local_port,const u8 remote_ipv6[16],u16 remote_port,void* context);
using UdpIpv6Handler = void (*)(const u8 source_ipv6[16], u16 source_port, const u8* payload, u16 payload_size, void* context);
struct Ipv4Route { u32 network,mask,gateway;u16 metric;bool valid; };
struct Ipv6Route { u8 prefix[16];u8 prefix_length;u8 gateway[16];u16 metric;u64 expires_at;bool valid; };
Status add_ipv4_route(u32 network,u32 mask,u32 gateway,u16 metric=100);
bool lookup_ipv4_route(u32 destination,u32* next_hop);
Status add_ipv6_route(const u8 prefix[16],u8 prefix_length,const u8 gateway[16],u16 metric=100);
bool lookup_ipv6_route(const u8 destination[16],u8 next_hop[16]);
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
Status resolve_ipv4_neighbor(u32 destination_ipv4,MacAddress* output);
Status send_udp_auto(u32 destination_ipv4,u16 source_port,u16 destination_port,const void* payload,u16 payload_size);
Status send_udp(u32 destination_ipv4, const MacAddress& destination_mac,
                u16 source_port, u16 destination_port, const void* payload, u16 payload_size);
Status listen_tcp(u16 port, TcpHandler handler, void* context);
Status listen_tcp_with_accept(u16 port,TcpHandler handler,TcpAcceptHandler accept_handler,void* context);
Status unlisten_tcp(u16 port,void* context);
Status listen_tcp_ipv6(u16 port, TcpIpv6Handler handler, void* context);
Status listen_tcp_ipv6_with_accept(u16 port,TcpIpv6Handler handler,TcpAcceptIpv6Handler accept_handler,void* context);
Status unlisten_tcp_ipv6(u16 port,void* context);
Status connect_tcp(u16 local_port,u32 remote_ipv4,u16 remote_port,TcpHandler handler,
                   TcpConnectHandler connected,void* context);
Status connect_tcp_ipv6(u16 local_port,const u8 remote_ipv6[16],u16 remote_port,
                        TcpIpv6Handler handler,TcpConnectIpv6Handler connected,void* context);
Status send_tcp(u16 local_port, u32 remote_ipv4, u16 remote_port, const void* payload, u16 payload_size);
Status send_tcp_ipv6(u16 local_port, const u8 remote_ipv6[16], u16 remote_port, const void* payload, u16 payload_size);
Status close_tcp(u16 local_port,u32 remote_ipv4,u16 remote_port);
Status close_tcp_ipv6(u16 local_port,const u8 remote_ipv6[16],u16 remote_port);
u32 tcp_connection_count();

enum class SocketFamily:u8 { IPv4=0,IPv6=1 };
enum class SocketType:u8 { Datagram=0,Stream=1 };
struct SocketAddress { SocketFamily family;u8 reserved;u16 port;u32 ipv4;u8 ipv6[16]; };
static_assert(sizeof(SocketAddress)==24,"SocketAddress is part of the user syscall ABI");
Status socket_open(u64 process_id,SocketFamily family,SocketType type,u32* handle);
Status socket_bind(u64 process_id,u32 handle,u16 port);
Status socket_listen(u64 process_id,u32 handle);
Status socket_accept(u64 process_id,u32 handle,u32* accepted_handle);
Status socket_connect(u64 process_id,u32 handle,const SocketAddress* peer);
Status socket_send(u64 process_id,u32 handle,const void* payload,u16 size);
Status socket_receive(u64 process_id,u32 handle,void* output,u16 capacity,u16* received,SocketAddress* peer);
Status socket_shutdown_write(u64 process_id,u32 handle);
Status socket_close(u64 process_id,u32 handle);
u32 close_process_sockets(u64 process_id);
Status dhcp_start();
DhcpState dhcp_state();
}
