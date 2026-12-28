#include <zenith/network/interface.hpp>
#include <zenith/network/packet.hpp>
#include <zenith/network/stack.hpp>
#include <zenith/drivers/network/e1000.hpp>
#include <zenith/kernel/spinlock.hpp>
#include <zenith/process/process.hpp>
extern "C" zenith::u64 zenith_interrupt_timer_ticks();

namespace zenith::network::interface {
Status add_ipv6_route_expiring(const u8 prefix[16],u8 prefix_length,const u8 gateway[16],
                               u16 metric,u64 expires_at);
void remove_ipv6_route(const u8 prefix[16],u8 prefix_length,const u8 gateway[16]);
namespace {
bool active = false;
u32 local_ipv4 = 0;
MacAddress local_mac{};
struct ArpEntry { u32 ipv4; MacAddress mac; bool valid; u64 updated_at; };
ArpEntry arp_cache[16]{};
u32 arp_cursor=0;
Ipv4Route ipv4_routes[16]{};
Ipv6Route ipv6_routes[16]{};
zenith::kernel::synchronization::Spinlock route_lock;
zenith::kernel::synchronization::Spinlock arp_lock;
u16 ip_identification = 1;
u8 local_ipv6[16]{};
bool ipv6_configured=false;
u8 manual_ipv6[16]{};bool manual_ipv6_configured=false;
u8 slaac_ipv6[16]{};
bool slaac_pending=false,slaac_configured=false,slaac_duplicate=false,slaac_deprecated=false;
u64 slaac_dad_deadline=0,slaac_valid_until=0,slaac_preferred_until=0;
struct UdpIpv6Binding { u16 port; UdpIpv6Handler handler; void* context; };
UdpIpv6Binding udp6_bindings[32]{};
enum class NeighborState : u8 { Invalid, Reachable, Stale, Probe };
constexpr u64 kNeighborReachableTicks = 3000; // 30 seconds at the 100 Hz kernel tick.
constexpr u64 kNeighborCacheLifetimeTicks = 30000; // Retain stale mappings for at most five minutes.
constexpr u64 kNeighborProbeIntervalTicks = 100;
constexpr u8 kNeighborMaximumProbes = 3;
struct NeighborEntry {
    u8 address[16];
    MacAddress mac;
    bool valid;
    NeighborState state;
    u64 updated_at;
    u64 probe_at;
    u8 probes;
};
NeighborEntry neighbor_cache[16]{};
u32 neighbor_cursor=0;
zenith::kernel::synchronization::Spinlock neighbor_lock;
Statistics counters{};
struct UdpBinding { u16 port; UdpHandler handler; void* context; };
UdpBinding udp_bindings[32]{};
DhcpState dhcp_status = DhcpState::Disabled;
u32 dhcp_subnet_mask=0xFFFFFF00U,dhcp_router=0;
using TcpWindowHandler=u16(*)(void*); using TcpCloseHandler=void(*)(void*);
struct TcpListener { u16 port; TcpHandler handler; void* context; TcpAcceptHandler accept_handler; TcpWindowHandler window_handler; TcpCloseHandler close_handler; };
enum class TcpConnectionState : u8 { Closed, SynSent, SynReceived, Established, FinWait1, FinWait2, Closing, CloseWait, LastAck, TimeWait };
constexpr u32 kTcpMaximumOutstanding=4;
constexpr u32 kTcpMaximumReordered=4;
constexpr u32 kTcpReceiveWindow=4096;
struct TcpFlight {
    bool active;
    u32 sequence;
    u32 sequence_length;
    u8 flags;
    u16 payload_size;
    u8 retries;
    bool sacked;
    u16 sacked_count;
    u8 sacked_map[183];
    u64 last_tick;
    u8 payload[1460];
};
struct TcpReorderedSegment {
    bool valid;
    u32 sequence;
    u16 payload_size;
    u8 payload[1460];
};
struct TcpConnection {
    TcpConnectionState state;
    u32 remote_ipv4;
    u8 remote_ipv6[16];
    u8 local_ipv6[16];
    bool ipv6;
    MacAddress remote_mac;
    u16 local_port;
    u16 remote_port;
    u32 local_sequence;
    u32 remote_sequence;
    TcpHandler handler;
    TcpIpv6Handler handler6;
    TcpAcceptHandler accept_handler;
    TcpAcceptIpv6Handler accept_handler6;
    TcpConnectHandler connect_handler;
    TcpConnectIpv6Handler connect_handler6;
    TcpWindowHandler window_handler; TcpCloseHandler close_handler; void* window_context;
    void* context; bool local_fin_acked; bool remote_fin_received; u64 state_since; u16 last_advertised_window;
    u32 peer_window;
    u16 peer_mss;
    u8 peer_window_scale;
    bool window_scaling_negotiated;
    bool sack_negotiated;
    bool timestamps_negotiated;
    u32 peer_timestamp;
    u8 pending_payload[5840];
    u16 pending_size;
    u16 pending_offset;
    u64 persist_last_probe;
    u32 persist_interval;
    bool persist_probe_active;
    u32 congestion_window;
    u32 slow_start_threshold;
    u32 duplicate_ack_count;
    u32 last_acknowledgement;
    u64 retransmission_timeout;
    TcpFlight flights[kTcpMaximumOutstanding];
    TcpReorderedSegment reordered[kTcpMaximumReordered];
};
TcpListener tcp_listeners[32]{};
struct TcpListener6 { u16 port; TcpIpv6Handler handler; void* context; TcpAcceptIpv6Handler accept_handler; TcpWindowHandler window_handler; TcpCloseHandler close_handler; };
TcpListener6 tcp6_listeners[32]{};
TcpConnection tcp_connections[32]{};
enum class SocketState:u8 { Free,Created,Bound,Listening,Connecting,Connected };
constexpr u32 kMaximumSockets=32,kSocketStreamBytes=16384,kSocketDatagrams=8;
struct SocketDatagram {
    u16 size;
    SocketAddress peer;
    u8 bytes[1472];
};
struct SocketRecord {
    u64 owner_process;
    u32 handle;
    u32 parent_handle;
    SocketFamily family;
    SocketType type;
    SocketState state;
    u16 local_port;
    SocketAddress peer;
    bool peer_valid;
    u32 accept_queue[kSocketDatagrams];
    u8 accept_head,accept_count;
    u8 stream_bytes[kSocketStreamBytes];
    u32 stream_head,stream_tail,stream_count;
    SocketDatagram datagrams[kSocketDatagrams];
    u8 datagram_head,datagram_tail,datagram_count;
    bool peer_closed; bool local_write_closed;
};
SocketRecord sockets[kMaximumSockets]{};
u32 next_socket_handle=1;
zenith::kernel::synchronization::Spinlock socket_lock;
u16 socket_tcp_receive_window(void* context); void socket_tcp_peer_closed(void* context);
constexpr u32 kDhcpXid = 0x5A454E49U;

u16 current_tcp_receive_window(const TcpConnection& connection) {
    const u16 available=connection.window_handler?
        connection.window_handler(connection.window_context):static_cast<u16>(kTcpReceiveWindow);
    u32 reordered=0;
    for(const auto& segment:connection.reordered) if(segment.valid) reordered+=segment.payload_size;
    if(reordered>=available) return 0;
    const u32 remaining=available-reordered;
    return static_cast<u16>(remaining>kTcpReceiveWindow?kTcpReceiveWindow:remaining);
}
void debug_marker(const char* value) {
#if !defined(ZENITH_NETWORK_HOST_TEST)
    while(*value) { const u8 byte=static_cast<u8>(*value++); asm volatile("outb %0, $0xE9"::"a"(byte)); }
#else
    (void)value;
#endif
}
u16 read_be16(const u8* p) { return static_cast<u16>((static_cast<u16>(p[0])<<8)|p[1]); }
u32 read_be32(const u8* p) { return (static_cast<u32>(p[0])<<24)|(static_cast<u32>(p[1])<<16)|(static_cast<u32>(p[2])<<8)|p[3]; }
void put16(u8* p, u16 value) { p[0] = static_cast<u8>(value >> 8); p[1] = static_cast<u8>(value); }
void put32(u8* p, u32 value) {
    p[0] = static_cast<u8>(value >> 24); p[1] = static_cast<u8>(value >> 16);
    p[2] = static_cast<u8>(value >> 8); p[3] = static_cast<u8>(value);
}
bool same_mac(const u8* a, const MacAddress& b) {
    for (u32 i = 0; i < 6; ++i) if (a[i] != b.bytes[i]) return false;
    return true;
}
bool broadcast_mac(const u8* a) {
    for (u32 i = 0; i < 6; ++i) if (a[i] != 0xFF) return false;
    return true;
}

bool equal_ipv6(const u8* a,const u8* b) {
    if(!a||!b) return false;
    for(u32 i=0;i<16;++i) if(a[i]!=b[i]) return false;
    return true;
}
bool zero_ipv6(const u8* address) {
    for(u32 i=0;i<16;++i) if(address[i]) return false;
    return true;
}
bool multicast_ipv6(const u8* address) { return address && address[0]==0xFF; }
bool link_local_ipv6(const u8* address) {
    return address&&address[0]==0xFE&&(address[1]&0xC0U)==0x80U;
}
bool is_local_ipv6(const u8* address) {
    return address&&(equal_ipv6(address,local_ipv6)||
        (manual_ipv6_configured&&equal_ipv6(address,manual_ipv6))||
        (slaac_configured&&equal_ipv6(address,slaac_ipv6)));
}
const u8* select_ipv6_source(const u8* destination) {
    if(!destination||link_local_ipv6(destination)||(multicast_ipv6(destination)&&destination[1]==0x02))
        return local_ipv6;
    if(slaac_configured&&!slaac_deprecated) return slaac_ipv6;
    if(manual_ipv6_configured) return manual_ipv6;
    if(slaac_configured) return slaac_ipv6;
    return local_ipv6;
}

bool solicited_node_multicast(const u8* address,const u8* target) {
    if(!address||!target||address[0]!=0xFF||address[1]!=0x02) return false;
    for(u32 i=2;i<11;++i) if(address[i]) return false;
    if(address[11]!=1||address[12]!=0xFF) return false;
    return address[13]==target[13]&&address[14]==target[14]&&address[15]==target[15];
}
void remember_neighbor(const u8 address[16],const u8 mac[6],bool solicited=false) {
    if(!address||!mac||zero_ipv6(address)||multicast_ipv6(address)) return;
    zenith::kernel::synchronization::LockGuard guard(neighbor_lock);
    u32 selected=16;
    for(u32 i=0;i<16;++i) {
        if(neighbor_cache[i].valid&&equal_ipv6(neighbor_cache[i].address,address)) {
            selected=i; break;
        }
        if(!neighbor_cache[i].valid&&selected==16) selected=i;
    }
    if(selected==16) {
        selected=neighbor_cursor++%16;
        for(u32 i=0;i<16;++i)
            if(neighbor_cache[i].updated_at<neighbor_cache[selected].updated_at) selected=i;
    }
    NeighborEntry& entry=neighbor_cache[selected];
    for(u32 i=0;i<16;++i) entry.address[i]=address[i];
    for(u32 i=0;i<6;++i) entry.mac.bytes[i]=mac[i];
    entry.valid=true;
    entry.state=solicited?NeighborState::Reachable:NeighborState::Stale;
    entry.updated_at=zenith_interrupt_timer_ticks();
    entry.probe_at=0;
    entry.probes=0;
}
u16 checksum_ipv6_transport(const u8 source[16],const u8 destination[16],
                            const u8* payload,u32 length,u8 protocol) {
    u8 pseudo[40+1500]{};
    if(length>1500) return 0;
    for(u32 i=0;i<16;++i) { pseudo[i]=source[i]; pseudo[16+i]=destination[i]; }
    pseudo[32]=static_cast<u8>(length>>24);
    pseudo[33]=static_cast<u8>(length>>16);
    pseudo[34]=static_cast<u8>(length>>8);
    pseudo[35]=static_cast<u8>(length);
    pseudo[39]=protocol;
    for(u32 i=0;i<length;++i) pseudo[40+i]=payload[i];
    return checksum(pseudo,40+length);
}
Status transmit_ipv6_from(const u8 source_ip[16],const u8 destination_ip[16],
                          const MacAddress& destination_mac,u8 next_header,
                          const void* payload,u16 payload_size,u8 hop_limit=64) {
    if(!source_ip||!destination_ip||(!payload&&payload_size)||payload_size>1452) return Status::InvalidArgument;
    u8 frame[14+40+1452]{};
    for(u32 i=0;i<6;++i) { frame[i]=destination_mac.bytes[i]; frame[6+i]=local_mac.bytes[i]; }
    put16(frame+12,0x86DD);
    u8* ip=frame+14;ip[0]=0x60;put16(ip+4,payload_size);ip[6]=next_header;ip[7]=hop_limit;
    for(u32 i=0;i<16;++i) { ip[8+i]=source_ip[i]; ip[24+i]=destination_ip[i]; }
    const auto* bytes=static_cast<const u8*>(payload);
    for(u32 i=0;i<payload_size;++i) ip[40+i]=bytes[i];
    if(drivers::network::e1000::send(frame,static_cast<u16>(14+40+payload_size))!=
       drivers::network::e1000::Status::Success) return Status::DeviceError;
    ++counters.frames_sent;return Status::Success;
}
Status transmit_ipv6(const u8 destination_ip[16],const MacAddress& destination_mac,
                     u8 next_header,const void* payload,u16 payload_size,u8 hop_limit=64) {
    return transmit_ipv6_from(select_ipv6_source(destination_ip),destination_ip,destination_mac,
                              next_header,payload,payload_size,hop_limit);
}
Status transmit_neighbor_advertisement(const EthernetFrame& ethernet,const Ipv6Packet& ip,
                                       const u8* request) {
    if(!request) return Status::InvalidArgument;
    const u8* target=request+8;
    u8 destination_ip[16]{};MacAddress destination_mac{};
    const bool dad=zero_ipv6(ip.source);
    if(dad) { destination_ip[0]=0xFF;destination_ip[1]=0x02;destination_ip[15]=1;
        destination_mac={{0x33,0x33,0,0,0,1}};
    } else { for(u32 i=0;i<16;++i) destination_ip[i]=ip.source[i];
        for(u32 i=0;i<6;++i) destination_mac.bytes[i]=ethernet.source[i]; }
    u8 advertisement[32]{};advertisement[0]=136;advertisement[4]=0x20;
    if(!dad) advertisement[4]|=0x40;
    for(u32 i=0;i<16;++i) advertisement[8+i]=target[i];
    advertisement[24]=2;advertisement[25]=1;
    for(u32 i=0;i<6;++i) advertisement[26+i]=local_mac.bytes[i];
    put16(advertisement+2,checksum_ipv6_transport(target,destination_ip,
        advertisement,sizeof(advertisement),58));
    return transmit_ipv6_from(target,destination_ip,destination_mac,58,
                              advertisement,sizeof(advertisement));
}
Status send_slaac_dad_probe(const u8 candidate[16]) {
    u8 destination[16]={0xFF,0x02,0,0,0,0,0,0,0,0,0,1,0xFF,
                        candidate[13],candidate[14],candidate[15]};
    MacAddress mac{{0x33,0x33,0xFF,candidate[13],candidate[14],candidate[15]}};
    u8 solicitation[24]{};solicitation[0]=135;
    for(u32 i=0;i<16;++i) solicitation[8+i]=candidate[i];
    const u8 unspecified[16]{};
    put16(solicitation+2,checksum_ipv6_transport(unspecified,destination,
        solicitation,sizeof(solicitation),58));
    return transmit_ipv6_from(unspecified,destination,mac,58,solicitation,sizeof(solicitation),255);
}
void poll_slaac() {
    const u64 now=zenith_interrupt_timer_ticks();
    if(slaac_pending&&now>=slaac_dad_deadline) {
        slaac_pending=false;
        if(!slaac_duplicate) slaac_configured=true;
        else slaac_configured=false;
    }
    if(slaac_configured&&slaac_valid_until&&now>=slaac_valid_until) {
        slaac_configured=false;slaac_deprecated=false;
        for(u32 i=0;i<16;++i) slaac_ipv6[i]=0;
    } else if(slaac_configured&&slaac_preferred_until&&now>=slaac_preferred_until) {
        slaac_deprecated=true;
    }
}
Status configure_slaac_prefix(const u8 prefix[16],u32 valid_lifetime,u32 preferred_lifetime) {
    if(!prefix||preferred_lifetime>valid_lifetime||prefix[0]==0xFF||link_local_ipv6(prefix))
        return Status::InvalidArgument;
    u8 candidate[16]{};for(u32 i=0;i<8;++i) candidate[i]=prefix[i];
    candidate[8]=static_cast<u8>(local_mac.bytes[0]^0x02U);
    candidate[9]=local_mac.bytes[1];candidate[10]=local_mac.bytes[2];
    candidate[11]=0xFF;candidate[12]=0xFE;
    candidate[13]=local_mac.bytes[3];candidate[14]=local_mac.bytes[4];candidate[15]=local_mac.bytes[5];
    const u64 now=zenith_interrupt_timer_ticks();
    if(!valid_lifetime) {
        const u64 remaining=slaac_valid_until>now?slaac_valid_until-now:0;
        if(slaac_configured&&equal_ipv6(candidate,slaac_ipv6)&&remaining>720000U) {
            slaac_valid_until=now+720000U;slaac_preferred_until=now;slaac_deprecated=true;
            return Status::Success;
        }
        if(slaac_pending&&equal_ipv6(candidate,slaac_ipv6)) slaac_pending=false;
        if(equal_ipv6(candidate,slaac_ipv6)) {
            slaac_configured=false;slaac_deprecated=false;slaac_valid_until=slaac_preferred_until=0;
            for(u32 i=0;i<16;++i) slaac_ipv6[i]=0;
        }
        return Status::Success;
    }
    const u64 valid_ticks=static_cast<u64>(valid_lifetime)*100U;
    const u64 preferred_ticks=static_cast<u64>(preferred_lifetime)*100U;
    if(slaac_configured&&equal_ipv6(candidate,slaac_ipv6)) {
        const u64 remaining=slaac_valid_until>now?slaac_valid_until-now:0;
        slaac_valid_until=now+((valid_ticks<720000U&&remaining>720000U)?720000U:valid_ticks);
        slaac_preferred_until=now+preferred_ticks;slaac_deprecated=preferred_lifetime==0;
        return Status::Success;
    }
    if(slaac_pending&&equal_ipv6(candidate,slaac_ipv6)) {
        slaac_valid_until=now+valid_ticks;slaac_preferred_until=now+preferred_ticks;
        return Status::Pending;
    }
    if(slaac_duplicate&&equal_ipv6(candidate,slaac_ipv6)) return Status::DeviceError;
    for(u32 i=0;i<16;++i) slaac_ipv6[i]=candidate[i];
    slaac_pending=true;slaac_configured=false;slaac_duplicate=false;slaac_deprecated=false;
    slaac_valid_until=now+valid_ticks;slaac_preferred_until=now+preferred_ticks;
    slaac_dad_deadline=now+100U;
    const Status result=send_slaac_dad_probe(candidate);
    if(result!=Status::Success) { slaac_pending=false;slaac_valid_until=slaac_preferred_until=0;return result; }
    return Status::Pending;
}
Status handle_tcp_ipv6(const EthernetFrame& ethernet,const Ipv6Packet& ip);
Status handle_ipv6(const EthernetFrame& ethernet) {
    Ipv6Packet ip{};
    if(parse_ipv6(ethernet.payload,ethernet.payload_size,&ip)!=network::Status::Success) {
        ++counters.frames_dropped; return Status::Unsupported;
    }
    if(!ipv6_configured||(!is_local_ipv6(ip.destination)&&!multicast_ipv6(ip.destination))) {
        ++counters.frames_dropped; return Status::Unsupported;
    }
    if(ip.next_header==17) {
        UdpDatagram udp{};
        if(parse_udp(ip.payload,ip.payload_size,&udp)!=network::Status::Success||
           !verify_udp_ipv6_checksum(ip.source,ip.destination,ip.payload,ip.payload_size)) {
            ++counters.frames_dropped; return Status::Unsupported;
        }
        for(u32 i=0;i<32;++i) if(udp6_bindings[i].handler&&udp6_bindings[i].port==udp.destination_port) {
            udp6_bindings[i].handler(ip.source,udp.source_port,udp.payload,
                                     static_cast<u16>(udp.payload_size),udp6_bindings[i].context);
            return Status::Success;
        }
        return Status::Unsupported;
    }
    if(ip.next_header==6) {
        if(!is_local_ipv6(ip.destination)) return Status::Unsupported;
        return handle_tcp_ipv6(ethernet,ip);
    }
    if(ip.next_header!=58||ip.payload_size<8||
       !verify_icmpv6_checksum(ip.source,ip.destination,ip.payload,ip.payload_size)) {
        ++counters.frames_dropped; return Status::Unsupported;
    }
    const auto* icmp=ip.payload;
    if(icmp[1]!=0) return Status::Unsupported;
    if(icmp[0]==134) {
        if(ip.hop_limit!=255||ip.payload_size<16||ip.source[0]!=0xFE||
           (ip.source[1]&0xC0U)!=0x80U) return Status::Unsupported;
        const u16 router_lifetime=read_be16(icmp+6);
        const u64 now=zenith_interrupt_timer_ticks();
        MacAddress router_mac{};bool has_router_mac=false;
        u64 option=16;
        while(option<ip.payload_size) {
            if(ip.payload_size-option<2||icmp[option+1]==0) return Status::Unsupported;
            const u64 option_size=static_cast<u64>(icmp[option+1])*8U;
            if(option_size>ip.payload_size-option) return Status::Unsupported;
            if(icmp[option]==1) {
                if(option_size!=8) return Status::Unsupported;
                for(u32 i=0;i<6;++i) router_mac.bytes[i]=icmp[option+2+i];
                for(u32 i=0;i<6;++i)
                    if(router_mac.bytes[i]!=ethernet.source[i]) return Status::Unsupported;
                has_router_mac=true;
            } else if(icmp[option]==3) {
                if(option_size!=32||icmp[option+2]>128) return Status::Unsupported;
                const u8 prefix_length=icmp[option+2];
                const u8 flags=icmp[option+3];
                const u32 valid_lifetime=read_be32(icmp+option+4);
                const u32 preferred_lifetime=read_be32(icmp+option+8);
                u8 prefix[16]{};for(u32 i=0;i<16;++i) prefix[i]=icmp[option+16+i];
                const u8 zero_gateway[16]{};
                if(flags&0x80U) {
                    if(valid_lifetime)
                        (void)add_ipv6_route_expiring(prefix,prefix_length,zero_gateway,10,
                            now+static_cast<u64>(valid_lifetime)*100U);
                    else remove_ipv6_route(prefix,prefix_length,zero_gateway);
                }
                if((flags&0x40U)&&prefix_length==64&&preferred_lifetime<=valid_lifetime)
                    (void)configure_slaac_prefix(prefix,valid_lifetime,preferred_lifetime);
            }
            option+=option_size;
        }
        const u8 default_prefix[16]{};
        if(router_lifetime) {
            (void)add_ipv6_route_expiring(default_prefix,0,ip.source,100,
                now+static_cast<u64>(router_lifetime)*100U);
            if(has_router_mac) remember_neighbor(ip.source,router_mac.bytes,true);
        } else {
            remove_ipv6_route(default_prefix,0,ip.source);
        }
        return Status::Success;
    }
    if(icmp[0]==135) {
        if(ip.hop_limit!=255||ip.payload_size<24||multicast_ipv6(ip.source)) return Status::Unsupported;
        if(slaac_pending&&equal_ipv6(icmp+8,slaac_ipv6)) { slaac_duplicate=true;return Status::Success; }
        if(!is_local_ipv6(icmp+8)||(!equal_ipv6(ip.destination,icmp+8)&&
           !solicited_node_multicast(ip.destination,icmp+8))) return Status::Unsupported;
        u64 option=24;
        bool source_option=false;
        while(option<ip.payload_size) {
            if(ip.payload_size-option<2||icmp[option+1]==0) return Status::Unsupported;
            const u64 option_size=static_cast<u64>(icmp[option+1])*8;
            if(option_size>ip.payload_size-option) return Status::Unsupported;
            if(icmp[option]==1) {
                if(option_size!=8||zero_ipv6(ip.source)) return Status::Unsupported;
                for(u32 i=0;i<6;++i) if(icmp[option+2+i]!=ethernet.source[i]) return Status::Unsupported;
                source_option=true;
            }
            option+=option_size;
        }
        if(!zero_ipv6(ip.source)) remember_neighbor(ip.source,ethernet.source,false);
        (void)source_option;
        return transmit_neighbor_advertisement(ethernet,ip,icmp);
    }
    if(icmp[0]==136) {
        if(ip.hop_limit!=255||ip.payload_size<24||zero_ipv6(ip.source)||
           multicast_ipv6(ip.source)||multicast_ipv6(icmp+8)) return Status::Unsupported;
        if(slaac_pending&&equal_ipv6(icmp+8,slaac_ipv6)) { slaac_duplicate=true;return Status::Success; }
        u64 option=24;
        bool target_option=false;
        u8 target_mac[6]{};
        while(option<ip.payload_size) {
            if(ip.payload_size-option<2||icmp[option+1]==0) return Status::Unsupported;
            const u64 option_size=static_cast<u64>(icmp[option+1])*8;
            if(option_size>ip.payload_size-option) return Status::Unsupported;
            if(icmp[option]==2) {
                if(option_size!=8) return Status::Unsupported;
                for(u32 i=0;i<6;++i) {
                    target_mac[i]=icmp[option+2+i];
                    if(target_mac[i]!=ethernet.source[i]) return Status::Unsupported;
                }
                target_option=true;
            }
            option+=option_size;
        }
        if(target_option) remember_neighbor(icmp+8,target_mac,(icmp[4]&0x40)!=0);
        return target_option?Status::Success:Status::Unsupported;
    }
    if(icmp[0]==128) {
        u8 reply[1452]{};
        if(ip.payload_size>sizeof(reply)) return Status::Unsupported;
        for(u32 i=0;i<ip.payload_size;++i) reply[i]=icmp[i];
        reply[0]=129; reply[2]=reply[3]=0;
        const u16 sum=checksum_ipv6_transport(ip.destination,ip.source,reply,
                                               static_cast<u32>(ip.payload_size),58);
        put16(reply+2,sum);
        MacAddress peer{}; for(u32 i=0;i<6;++i) peer.bytes[i]=ethernet.source[i];
        return transmit_ipv6_from(ip.destination,ip.source,peer,58,reply,static_cast<u16>(ip.payload_size));
    }
    return Status::Unsupported;
}
void remember_arp(u32 address,const MacAddress& mac) {
    if(!address) return;
    zenith::kernel::synchronization::LockGuard guard(arp_lock);
    u32 selected=16;
    for(u32 i=0;i<16;++i) {
        if(arp_cache[i].valid&&arp_cache[i].ipv4==address) { selected=i;break; }
        if(!arp_cache[i].valid&&selected==16) selected=i;
    }
    if(selected==16) selected=arp_cursor++%16;
    arp_cache[selected]={address,mac,true,zenith_interrupt_timer_ticks()};
}
bool arp_lookup(u32 address,MacAddress* output) {
    if(!address||!output) return false;
    zenith::kernel::synchronization::LockGuard guard(arp_lock);
    const u64 now=zenith_interrupt_timer_ticks();
    for(auto& entry:arp_cache) {
        if(!entry.valid||entry.ipv4!=address) continue;
        if(now-entry.updated_at>3000U) { entry.valid=false;continue; }
        *output=entry.mac;return true;
    }
    return false;
}
Status transmit_arp_request(u32 target) {
    if(!target) return Status::InvalidArgument;
    u8 output[14+28]{};
    for(u32 i=0;i<6;++i) output[i]=0xFF;
    for(u32 i=0;i<6;++i) output[6+i]=local_mac.bytes[i];
    put16(output+12,0x0806);
    MacAddress zero{};
    if(build_arp_ipv4(output+14,28,1,local_mac,local_ipv4,zero,target)!=StackStatus::Success)
        return Status::DeviceError;
    if(drivers::network::e1000::send(output,sizeof(output))!=drivers::network::e1000::Status::Success)
        return Status::DeviceError;
    ++counters.frames_sent;
    return Status::Success;
}
Status transmit_arp_reply(const EthernetFrame& ethernet, const ArpIpv4Packet& request) {
    u8 output[14 + 28]{};
    for (u32 i = 0; i < 6; ++i) { output[i] = request.sender_mac.bytes[i]; output[6 + i] = local_mac.bytes[i]; }
    put16(output + 12, 0x0806);
    if (build_arp_ipv4(output + 14, 28, 2, local_mac, local_ipv4,
                       request.sender_mac, request.sender_ipv4) != StackStatus::Success)
        return Status::DeviceError;
    (void)ethernet;
    const auto result = drivers::network::e1000::send(output, sizeof(output));
    if (result != drivers::network::e1000::Status::Success) return Status::DeviceError;
    ++counters.frames_sent;
    ++counters.arp_replies;
    return Status::Success;
}
Status transmit_icmp_reply(const EthernetFrame& ethernet, const Ipv4Packet& ip,
                           const Icmpv4Message& request) {
    u8 output[14 + 20 + 1500]{};
    for (u32 i = 0; i < 6; ++i) { output[i] = ethernet.source[i]; output[6 + i] = local_mac.bytes[i]; }
    put16(output + 12, 0x0800);
    u8* header = output + 14;
    u8* payload = header + 20;
    u64 icmp_size = 0;
    if (build_icmpv4_echo_reply(payload, 1500, request, &icmp_size) != StackStatus::Success ||
        icmp_size > 1480) return Status::DeviceError;
    header[0] = 0x45;
    put16(header + 2, static_cast<u16>(20 + icmp_size));
    put16(header + 4, ip_identification++);
    put16(header + 6, 0x4000);
    header[8] = 64;
    header[9] = 1;
    put32(header + 12, local_ipv4);
    put32(header + 16, ip.source);
    put16(header + 10, checksum(header, 20));
    const u16 frame_size = static_cast<u16>(14 + 20 + icmp_size);
    if (drivers::network::e1000::send(output, frame_size) != drivers::network::e1000::Status::Success)
        return Status::DeviceError;
    ++counters.frames_sent;
    ++counters.icmp_replies;
    return Status::Success;
}

u32 read_timestamp() {
    u32 low=0,high=0;
    asm volatile("rdtsc":"=a"(low),"=d"(high));
    return low^high;
}
Status transmit_tcp(u32 destination_ip,const MacAddress& destination_mac,
                    u16 source_port,u16 destination_port,u32 sequence,u32 acknowledgement,
                    u8 flags,const void* payload,u16 payload_size,
                    const u8* options=nullptr,u8 options_size=0,u16 advertised_window=kTcpReceiveWindow) {
    if((!payload&&payload_size)||payload_size>1460||options_size>40||
       (options_size%4)!=0||(!options&&options_size)) return Status::InvalidArgument;
    const u16 header_size=static_cast<u16>(20U+options_size);
    u8 output[14+20+60+1460]{};
    for(u32 i=0;i<6;++i) { output[i]=destination_mac.bytes[i]; output[6+i]=local_mac.bytes[i]; }
    put16(output+12,0x0800);
    u8* ip=output+14; u8* tcp=ip+20;
    put16(tcp,source_port); put16(tcp+2,destination_port);
    put32(tcp+4,sequence); put32(tcp+8,acknowledgement);
    tcp[12]=static_cast<u8>((header_size/4U)<<4); tcp[13]=flags;
    put16(tcp+14,advertised_window); put16(tcp+16,0); put16(tcp+18,0);
    for(u8 n=0;n<options_size;++n) tcp[20+n]=options[n];
    const auto* input=static_cast<const u8*>(payload);
    for(u16 n=0;n<payload_size;++n) tcp[header_size+n]=input[n];
    const u16 tcp_size=static_cast<u16>(header_size+payload_size);
    u8 pseudo[12+60+1460]{};
    put32(pseudo,local_ipv4); put32(pseudo+4,destination_ip);
    pseudo[9]=6; put16(pseudo+10,tcp_size);
    for(u16 n=0;n<tcp_size;++n) pseudo[12+n]=tcp[n];
    put16(tcp+16,checksum(pseudo,12+tcp_size));
    ip[0]=0x45; put16(ip+2,static_cast<u16>(20+tcp_size));
    put16(ip+4,ip_identification++); put16(ip+6,0x4000);
    ip[8]=64; ip[9]=6; put32(ip+12,local_ipv4); put32(ip+16,destination_ip);
    put16(ip+10,checksum(ip,20));
    const u16 frame_size=static_cast<u16>(14+20+tcp_size);
    if(drivers::network::e1000::send(output,frame_size)!=drivers::network::e1000::Status::Success)
        return Status::DeviceError;
    ++counters.frames_sent; ++counters.tcp_segments_sent;
    return Status::Success;
}

Status transmit_tcp_ipv6(const u8 source_ip[16],const u8 destination_ip[16],const MacAddress& destination_mac,
                         u16 source_port,u16 destination_port,u32 sequence,u32 acknowledgement,
                         u8 flags,const void* payload,u16 payload_size,
                         const u8* options=nullptr,u8 options_size=0,u16 advertised_window=kTcpReceiveWindow) {
    if(!source_ip||!destination_ip||(!payload&&payload_size)||payload_size>1460||options_size>40||
       (options_size%4)!=0||(!options&&options_size)) return Status::InvalidArgument;
    const u16 header_size=static_cast<u16>(20U+options_size);
    u8 output[14+40+60+1460]{};
    for(u32 i=0;i<6;++i){output[i]=destination_mac.bytes[i];output[6+i]=local_mac.bytes[i];}
    put16(output+12,0x86DD);
    u8* ip=output+14;u8* tcp=ip+40;
    ip[0]=0x60;put16(ip+4,static_cast<u16>(header_size+payload_size));ip[6]=6;ip[7]=64;
    for(u32 i=0;i<16;++i){ip[8+i]=source_ip[i];ip[24+i]=destination_ip[i];}
    put16(tcp,source_port);put16(tcp+2,destination_port);
    put32(tcp+4,sequence);put32(tcp+8,acknowledgement);
    tcp[12]=static_cast<u8>((header_size/4U)<<4);tcp[13]=flags;put16(tcp+14,advertised_window);
    for(u8 n=0;n<options_size;++n)tcp[20+n]=options[n];
    const auto* input=static_cast<const u8*>(payload);
    for(u16 n=0;n<payload_size;++n)tcp[header_size+n]=input[n];
    put16(tcp+16,checksum_ipv6_transport(source_ip,destination_ip,tcp,header_size+payload_size,6));
    const u16 frame_size=static_cast<u16>(14+40+header_size+payload_size);
    if(drivers::network::e1000::send(output,frame_size)!=drivers::network::e1000::Status::Success)
        return Status::DeviceError;
    ++counters.frames_sent;++counters.tcp_segments_sent;
    return Status::Success;
}

u8 build_tcp_syn_options(const TcpConnection& connection,u8 options[24]) {
    for(u8 i=0;i<24;++i) options[i]=1;
    options[0]=2; options[1]=4; options[2]=0x05; options[3]=0xB4;
    options[5]=3; options[6]=3; options[7]=0;
    options[8]=4; options[9]=2;
    if(connection.timestamps_negotiated) {
        options[12]=8; options[13]=10;
        put32(options+14,static_cast<u32>(zenith_interrupt_timer_ticks()));
        put32(options+18,connection.peer_timestamp);
        return 24;
    }
    return 12;
}
Status transmit_tcp_connection(const TcpConnection& connection,u32 sequence,u32 acknowledgement,
                               u8 flags,const void* payload,u16 payload_size) {
    u8 options[24]{}; u8 option_size=0;
    if(flags&0x02U) {
        option_size=build_tcp_syn_options(connection,options);
    } else if(connection.timestamps_negotiated) {
        options[0]=1; options[1]=1; options[2]=8; options[3]=10;
        put32(options+4,static_cast<u32>(zenith_interrupt_timer_ticks()));
        put32(options+8,connection.peer_timestamp);
        option_size=12;
    }
    if(connection.ipv6)
        return transmit_tcp_ipv6(connection.local_ipv6,connection.remote_ipv6,connection.remote_mac,
                                 connection.local_port,connection.remote_port,sequence,
                                 acknowledgement,flags,payload,payload_size,
                                 option_size?options:nullptr,option_size,current_tcp_receive_window(connection));
    return transmit_tcp(connection.remote_ipv4,connection.remote_mac,
                        connection.local_port,connection.remote_port,sequence,
                        acknowledgement,flags,payload,payload_size,
                        option_size?options:nullptr,option_size,current_tcp_receive_window(connection));
}
void apply_tcp_sack(TcpConnection& connection,const TcpOptions& options) {
    if(!connection.sack_negotiated) return;
    for(auto& flight:connection.flights) {
        if(!flight.active||!flight.payload_size) continue;
        for(u8 block=0;block<options.sack_block_count;++block) {
            const u32 left=options.sack_left[block],right=options.sack_right[block];
            for(u16 offset=0;offset<flight.payload_size;++offset) {
                const u32 sequence=flight.sequence+offset;
                if(static_cast<i32>(sequence-left)<0||static_cast<i32>(right-sequence)<=0) continue;
                const u32 byte=offset>>3,bit=1U<<(offset&7U);
                if(!(flight.sacked_map[byte]&bit)) {
                    flight.sacked_map[byte]=static_cast<u8>(flight.sacked_map[byte]|bit);
                    ++flight.sacked_count;
                }
            }
        }
        flight.sacked=flight.sacked_count>=flight.payload_size;
    }
}
bool retransmit_tcp_flight(TcpConnection& connection,TcpFlight& flight) {
    if(!flight.active||flight.sacked) return true;
    if(!flight.payload_size)
        return transmit_tcp_connection(connection,flight.sequence,connection.remote_sequence,
                                       flight.flags,nullptr,0)==Status::Success;
    u16 offset=0;
    bool sent=false;
    while(offset<flight.payload_size) {
        while(offset<flight.payload_size&&
              (flight.sacked_map[offset>>3]&(1U<<(offset&7U)))) ++offset;
        if(offset>=flight.payload_size) break;
        const u16 start=offset;
        while(offset<flight.payload_size&&
              !(flight.sacked_map[offset>>3]&(1U<<(offset&7U)))) ++offset;
        const u16 length=static_cast<u16>(offset-start);
        if(transmit_tcp_connection(connection,flight.sequence+start,connection.remote_sequence,
                                   flight.flags,flight.payload+start,length)!=Status::Success)
            return false;
        sent=true;
    }
    return sent;
}
Status transmit_tcp_connection_ack(TcpConnection& connection) {
    u8 options[40]{}; u8 option_size=0;
    if(connection.timestamps_negotiated) {
        options[0]=1; options[1]=1; options[2]=8; options[3]=10;
        put32(options+4,static_cast<u32>(zenith_interrupt_timer_ticks()));
        put32(options+8,connection.peer_timestamp);
        option_size=12;
    }
    if(connection.sack_negotiated) {
        u8 blocks=0;
        for(const auto& pending:connection.reordered)
            if(pending.valid&&blocks<3) ++blocks;
        if(blocks) {
            const u8 sack_length=static_cast<u8>(2U+8U*blocks);
            options[option_size]=5; options[option_size+1]=sack_length;
            u8 block=0;
            for(const auto& pending:connection.reordered) {
                if(!pending.valid||block>=blocks) continue;
                put32(options+option_size+2U+8U*block,pending.sequence);
                put32(options+option_size+6U+8U*block,pending.sequence+pending.payload_size);
                ++block;
            }
            option_size=static_cast<u8>(option_size+sack_length);
            while(option_size%4U) options[option_size++]=1;
        }
    }
    if(connection.ipv6)
        return transmit_tcp_ipv6(connection.local_ipv6,connection.remote_ipv6,connection.remote_mac,
            connection.local_port,connection.remote_port,connection.local_sequence,
            connection.remote_sequence,0x10,nullptr,0,option_size?options:nullptr,option_size);
    return transmit_tcp(connection.remote_ipv4,connection.remote_mac,
        connection.local_port,connection.remote_port,connection.local_sequence,
        connection.remote_sequence,0x10,nullptr,0,option_size?options:nullptr,option_size);
}

bool remember_tcp_transmission(TcpConnection& connection,u32 sequence,u32 length,
                                u8 flags,const void* payload,u16 payload_size) {
    if(payload_size>1460||(!payload&&payload_size)) return false;
    for(auto& flight:connection.flights) {
        if(flight.active) continue;
        flight={};
        flight.active=true;
        flight.sequence=sequence;
        flight.sequence_length=length;
        flight.flags=flags;
        flight.payload_size=payload_size;
        flight.last_tick=zenith_interrupt_timer_ticks();
        const auto* source=static_cast<const u8*>(payload);
        for(u16 i=0;i<payload_size;++i) flight.payload[i]=source[i];
        return true;
    }
    return false;
}
u32 acknowledge_tcp_transmissions(TcpConnection& connection,u32 acknowledgement) {
    u32 acknowledged_bytes=0;
    for(auto& flight:connection.flights) {
        if(!flight.active) continue;
        const u32 end=flight.sequence+flight.sequence_length;
        if(static_cast<i32>(acknowledgement-end)>=0&&
           static_cast<i32>(connection.local_sequence-acknowledgement)>=0) {
            acknowledged_bytes+=flight.sequence_length;
            if(flight.flags&0x01U) connection.local_fin_acked=true;
            flight.active=false;
            continue;
        }
        if(!flight.payload_size||static_cast<i32>(acknowledgement-flight.sequence)<=0||
           static_cast<i32>(end-acknowledgement)<=0||
           static_cast<i32>(connection.local_sequence-acknowledgement)<0) continue;
        const u32 consumed=acknowledgement-flight.sequence;
        if(consumed>=flight.payload_size) continue;
        for(u16 i=0;i<flight.payload_size-consumed;++i)
            flight.payload[i]=flight.payload[i+consumed];
        const u16 remaining=static_cast<u16>(flight.payload_size-consumed);
        u8 shifted[183]{};
        for(u16 i=0;i<remaining;++i)
            if(flight.sacked_map[(i+consumed)>>3]&(1U<<((i+consumed)&7U)))
                shifted[i>>3]=static_cast<u8>(shifted[i>>3]|(1U<<(i&7U)));
        for(u32 i=0;i<sizeof(flight.sacked_map);++i) flight.sacked_map[i]=shifted[i];
        flight.sacked_count=0;
        for(u16 i=0;i<remaining;++i)
            if(flight.sacked_map[i>>3]&(1U<<(i&7U))) ++flight.sacked_count;
        flight.sequence+=consumed;
        flight.sequence_length-=consumed;
        flight.payload_size=remaining;
        flight.sacked=flight.sacked_count>=remaining;
        flight.last_tick=zenith_interrupt_timer_ticks();
        acknowledged_bytes+=consumed;
    }
    return acknowledged_bytes;
}
bool queue_tcp_pending(TcpConnection& connection,const void* payload,u16 size) {
    if(!payload||!size||size>sizeof(connection.pending_payload)||connection.pending_size)
        return false;
    const auto* bytes=static_cast<const u8*>(payload);
    for(u16 i=0;i<size;++i) connection.pending_payload[i]=bytes[i];
    connection.pending_size=size;
    connection.pending_offset=0;
    connection.persist_last_probe=0;
    connection.persist_interval=100;
    connection.persist_probe_active=false;
    return true;
}
void flush_tcp_pending(TcpConnection& connection) {
    if(!connection.pending_size||connection.peer_window==0) return;
    u32 free_flights=0,outstanding_bytes=0;
    for(const auto& flight:connection.flights) {
        if(!flight.active) ++free_flights;
        else outstanding_bytes+=flight.sequence_length;
    }
    const u32 send_window=connection.peer_window<connection.congestion_window?
        connection.peer_window:connection.congestion_window;
    if(outstanding_bytes>=send_window) return;
    u32 available=send_window-outstanding_bytes;
    const u32 mss=connection.peer_mss?connection.peer_mss:1460U;
    while(connection.pending_offset<connection.pending_size&&free_flights&&available) {
        const u32 remaining=connection.pending_size-connection.pending_offset;
        u16 chunk=static_cast<u16>(remaining>mss?mss:remaining);
        if(chunk>available) chunk=static_cast<u16>(available);
        const u32 sequence=connection.local_sequence;
        const u8* bytes=connection.pending_payload+connection.pending_offset;
        if(transmit_tcp_connection(connection,sequence,connection.remote_sequence,
                                   0x18,bytes,chunk)!=Status::Success) break;
        if(!remember_tcp_transmission(connection,sequence,chunk,0x18,bytes,chunk)) break;
        connection.local_sequence+=chunk;
        connection.pending_offset=static_cast<u16>(connection.pending_offset+chunk);
        available-=chunk;
        --free_flights;
    }
    if(connection.pending_offset==connection.pending_size) {
        connection.pending_size=0;
        connection.pending_offset=0;
        connection.persist_probe_active=false;
        connection.persist_interval=100;
    }
}
void poll_tcp_persist(TcpConnection& connection,u64 now) {
    if(!connection.pending_size||connection.peer_window) return;
    if(!connection.persist_interval) connection.persist_interval=100;
    if(connection.persist_probe_active&&
       now-connection.persist_last_probe<connection.persist_interval) return;
    for(const auto& flight:connection.flights) if(flight.active) return;
    const u8 byte=connection.pending_payload[connection.pending_offset];
    if(transmit_tcp_connection(connection,connection.local_sequence,connection.remote_sequence,
                               0x18,&byte,1)==Status::Success) {
        connection.persist_probe_active=true;
        connection.persist_last_probe=now;
        if(connection.persist_interval<1000U) {
            connection.persist_interval*=2U;
            if(connection.persist_interval>1000U) connection.persist_interval=1000U;
        }
    }
}
void fast_retransmit(TcpConnection& connection) {
    for(auto& flight:connection.flights) {
        if(!flight.active||flight.sacked) continue;
        if(retransmit_tcp_flight(connection,flight)) {
            flight.last_tick=zenith_interrupt_timer_ticks();
            ++flight.retries;
            ++counters.tcp_retransmissions;
        }
        break;
    }
}
void poll_tcp_retransmissions() {
    const u64 now=zenith_interrupt_timer_ticks();
    for(auto& connection:tcp_connections) {
        if(connection.state==TcpConnectionState::Closed) continue;
        if(connection.state==TcpConnectionState::TimeWait) { if(now-connection.state_since>=12000U) connection={}; continue; }
        if(connection.state==TcpConnectionState::FinWait2&&now-connection.state_since>=12000U) { connection={};++counters.tcp_timeouts;continue; }
        if(connection.window_handler) { const u16 window=current_tcp_receive_window(connection); if(window!=connection.last_advertised_window&&transmit_tcp_connection_ack(connection)==Status::Success) connection.last_advertised_window=window; }
        bool expired=false;
        for(auto& flight:connection.flights) {
            if(!flight.active||flight.sacked||now-flight.last_tick<connection.retransmission_timeout) continue;
            if(flight.retries>=5) {
                connection={};
                ++counters.tcp_timeouts;
                debug_marker("ZENITH_TCP_RETRANSMIT_TIMEOUT\\n");
                expired=true;
                break;
            }
            connection.slow_start_threshold=connection.congestion_window/2U;
            if(connection.slow_start_threshold<2920U) connection.slow_start_threshold=2920U;
            connection.congestion_window=1460U;
            connection.retransmission_timeout=connection.retransmission_timeout<200U?
                connection.retransmission_timeout*2U:400U;
            const bool result=retransmit_tcp_flight(connection,flight);
            if(result) {
                ++flight.retries;
                flight.last_tick=now;
                ++counters.tcp_retransmissions;
                debug_marker("ZENITH_TCP_RETRANSMIT\\n");
            }
        }
        if(expired) continue;
        if(connection.peer_window) flush_tcp_pending(connection);
        else poll_tcp_persist(connection,now);
    }
}

TcpConnection* find_tcp_connection_ipv6(const u8 remote_ip[16],u16 local_port,u16 remote_port) {
    for(auto& connection:tcp_connections)
        if(connection.state!=TcpConnectionState::Closed&&connection.ipv6&&
           connection.local_port==local_port&&connection.remote_port==remote_port&&
           equal_ipv6(connection.remote_ipv6,remote_ip)) return &connection;
    return nullptr;
}
TcpConnection* find_tcp_connection(u32 remote_ip,u16 local_port,u16 remote_port) {
    for(auto& connection:tcp_connections)
        if(connection.state!=TcpConnectionState::Closed&&!connection.ipv6&&connection.remote_ipv4==remote_ip&&
           connection.local_port==local_port&&connection.remote_port==remote_port) return &connection;
    return nullptr;
}
Status handle_tcp(const EthernetFrame& ethernet,const Ipv4Packet& ip) {
    debug_marker("ZENITH_TCP_RX\\n");
    if(ip.destination!=local_ipv4) { debug_marker("ZENITH_TCP_WRONG_IP\\n"); return Status::Unsupported; }
    if(!verify_tcp_ipv4_checksum(ip.source,ip.destination,ip.payload,ip.payload_size)) {
        ++counters.tcp_checksum_errors; ++counters.frames_dropped;
        debug_marker("ZENITH_TCP_BAD_CHECKSUM\\n"); return Status::Unsupported;
    }
    TcpSegment segment{};
    TcpOptions tcp_options{};
    if(parse_tcp(ip.payload,ip.payload_size,&segment)!=StackStatus::Success||segment.payload_size>1460||
       parse_tcp_options(segment.options,segment.options_size,&tcp_options)!=StackStatus::Success) {
        ++counters.frames_dropped; return Status::Unsupported;
    }
    ++counters.tcp_segments_received;
    debug_marker("ZENITH_TCP_SEGMENT_VALID\\n");
    MacAddress peer{};
    for(u32 i=0;i<6;++i) peer.bytes[i]=ethernet.source[i];
    TcpConnection* connection=find_tcp_connection(ip.source,segment.destination_port,segment.source_port);
    const bool syn=(segment.flags&0x02U)!=0;
    const bool ack=(segment.flags&0x10U)!=0;
    const bool fin=(segment.flags&0x01U)!=0;
    const bool rst=(segment.flags&0x04U)!=0;
    if(rst) {
        if(connection) *connection={};
        return Status::Success;
    }
    if(!connection) {
        if(!syn||ack) return Status::Unsupported;
        debug_marker("ZENITH_TCP_SYN\\n");
        TcpListener* listener=nullptr;
        for(auto& item:tcp_listeners) if(item.handler&&item.port==segment.destination_port) { listener=&item; break; }
        if(!listener) {
            debug_marker("ZENITH_TCP_NO_LISTENER\\n");
            (void)transmit_tcp(ip.source,peer,segment.destination_port,segment.source_port,
                               0,segment.sequence+1,0x14,nullptr,0);
            return Status::Unsupported;
        }
        for(auto& item:tcp_connections) if(item.state==TcpConnectionState::Closed) { connection=&item; break; }
        if(!connection) return Status::DeviceError;
        *connection={};
        connection->state=TcpConnectionState::SynReceived;
        connection->remote_ipv4=ip.source;
        connection->remote_mac=peer;
        connection->local_port=segment.destination_port;
        connection->remote_port=segment.source_port;
        connection->local_sequence=read_timestamp();
        connection->remote_sequence=segment.sequence+1;
        connection->peer_window=segment.window;
        connection->peer_mss=tcp_options.has_mss?
            (tcp_options.maximum_segment_size<1460U?tcp_options.maximum_segment_size:1460U):536U;
        connection->window_scaling_negotiated=tcp_options.has_window_scale;
        connection->peer_window_scale=connection->window_scaling_negotiated?tcp_options.window_scale:0;
        connection->sack_negotiated=tcp_options.sack_permitted;
        connection->timestamps_negotiated=tcp_options.has_timestamps;
        connection->peer_timestamp=tcp_options.has_timestamps?tcp_options.timestamp_value:0;
        connection->congestion_window=5840U;
        connection->slow_start_threshold=65535U;
        connection->last_acknowledgement=connection->local_sequence;
        connection->retransmission_timeout=50U;
        connection->handler=listener->handler;
        connection->accept_handler=listener->accept_handler;
        connection->window_handler=listener->window_handler; connection->close_handler=listener->close_handler;
        connection->window_context=listener->context; connection->last_advertised_window=current_tcp_receive_window(*connection);
        connection->context=listener->context;
        if(transmit_tcp_connection(*connection,connection->local_sequence,
                                   connection->remote_sequence,0x12,nullptr,0)!=Status::Success||
           !remember_tcp_transmission(*connection,connection->local_sequence,1,0x12,nullptr,0)) {
            *connection={}; return Status::DeviceError;
        }
        ++connection->local_sequence;
        debug_marker("ZENITH_TCP_SYNACK_SENT\\n");
        return Status::Success;
    }
    connection->remote_mac=peer;
    if(connection->state==TcpConnectionState::SynSent) {
        if(!syn||!ack||segment.acknowledgement!=connection->local_sequence)
            return Status::Unsupported;
        connection->remote_sequence=segment.sequence+1U;
        connection->peer_window=segment.window;
        connection->peer_mss=tcp_options.has_mss?
            (tcp_options.maximum_segment_size<1460U?tcp_options.maximum_segment_size:1460U):536U;
        connection->window_scaling_negotiated=tcp_options.has_window_scale;
        connection->peer_window_scale=connection->window_scaling_negotiated?tcp_options.window_scale:0;
        connection->sack_negotiated=tcp_options.sack_permitted;
        connection->timestamps_negotiated=tcp_options.has_timestamps;
        connection->peer_timestamp=tcp_options.has_timestamps?tcp_options.timestamp_value:0;
        (void)acknowledge_tcp_transmissions(*connection,segment.acknowledgement);
        connection->last_acknowledgement=segment.acknowledgement;
        connection->state=TcpConnectionState::Established;
        if(connection->connect_handler)
            connection->connect_handler(connection->local_port,connection->remote_ipv4,
                                        connection->remote_port,connection->context);
        (void)transmit_tcp_connection_ack(*connection);
        return Status::Success;
    }
    if(connection->state==TcpConnectionState::SynReceived) {
        if(syn) {
            (void)transmit_tcp_connection(*connection,connection->local_sequence-1,
                                          connection->remote_sequence,0x12,nullptr,0);
            return Status::Success;
        }
        if(!ack||segment.acknowledgement!=connection->local_sequence||
           segment.sequence!=connection->remote_sequence) return Status::Unsupported;
        connection->peer_window=static_cast<u32>(segment.window) <<
            (connection->window_scaling_negotiated?connection->peer_window_scale:0);
        (void)acknowledge_tcp_transmissions(*connection,segment.acknowledgement);
        connection->last_acknowledgement=segment.acknowledgement;
        connection->state=TcpConnectionState::Established;
        ++counters.tcp_connections_accepted;
        if(connection->accept_handler)
            connection->accept_handler(connection->local_port,connection->remote_ipv4,
                                        connection->remote_port,connection->context);
        debug_marker("ZENITH_TCP_ESTABLISHED\\n");
        return Status::Success;
    }
    if(connection->state!=TcpConnectionState::Established&&connection->state!=TcpConnectionState::FinWait1&&connection->state!=TcpConnectionState::FinWait2&&connection->state!=TcpConnectionState::Closing&&connection->state!=TcpConnectionState::CloseWait&&connection->state!=TcpConnectionState::LastAck&&connection->state!=TcpConnectionState::TimeWait) return Status::Unsupported;
    if(connection->timestamps_negotiated&&tcp_options.has_timestamps)
        connection->peer_timestamp=tcp_options.timestamp_value;
    if(ack) {
        if(static_cast<i32>(segment.acknowledgement-connection->local_sequence)>0) {
            if(!connection->persist_probe_active||
               segment.acknowledgement!=connection->local_sequence+1U)
                return Status::Unsupported;
            ++connection->local_sequence;
            if(connection->pending_offset<connection->pending_size) ++connection->pending_offset;
            connection->persist_probe_active=false;connection->persist_interval=100;
            if(connection->pending_offset==connection->pending_size) {
                connection->pending_offset=0; connection->pending_size=0;
            }
        }
        if(segment.window) { connection->persist_probe_active=false;connection->persist_interval=100; }
        connection->peer_window=static_cast<u32>(segment.window) <<
            (connection->window_scaling_negotiated?connection->peer_window_scale:0);
        apply_tcp_sack(*connection,tcp_options);
        if(segment.acknowledgement==connection->last_acknowledgement) {
            ++connection->duplicate_ack_count;
            if(connection->duplicate_ack_count==3) {
                connection->slow_start_threshold=connection->congestion_window/2U;
                if(connection->slow_start_threshold<2920U) connection->slow_start_threshold=2920U;
                connection->congestion_window=connection->slow_start_threshold+4380U;
                fast_retransmit(*connection);
            }
        } else if(static_cast<i32>(segment.acknowledgement-connection->last_acknowledgement)>0) {
            const u32 newly_acked=acknowledge_tcp_transmissions(*connection,segment.acknowledgement);
            if(connection->local_fin_acked) { if(connection->state==TcpConnectionState::FinWait1) connection->state=TcpConnectionState::FinWait2; else if(connection->state==TcpConnectionState::Closing) connection->state=TcpConnectionState::TimeWait; else if(connection->state==TcpConnectionState::LastAck) connection->state=TcpConnectionState::Closed; connection->state_since=zenith_interrupt_timer_ticks(); connection->local_fin_acked=false; }
            connection->last_acknowledgement=segment.acknowledgement;
            connection->duplicate_ack_count=0;
            connection->retransmission_timeout=50U;
            if(newly_acked) {
                if(connection->congestion_window<connection->slow_start_threshold)
                    connection->congestion_window+=newly_acked;
                else {
                    const u32 increase=(1460U*newly_acked)/connection->congestion_window;
                    connection->congestion_window+=increase?increase:1U;
                }
            }
        }
    }
    if(segment.payload_size||fin) {
        const u32 expected=connection->remote_sequence;
        if(fin&&connection->remote_fin_received&&
           segment.sequence+static_cast<u32>(segment.payload_size)+1U==expected) {
            if(connection->state==TcpConnectionState::TimeWait)
                connection->state_since=zenith_interrupt_timer_ticks();
            (void)transmit_tcp_connection_ack(*connection);return Status::Success;
        }
        if(connection->remote_fin_received&&segment.payload_size) {
            (void)transmit_tcp_connection_ack(*connection);return Status::Success;
        }
        if(static_cast<i32>(segment.sequence-expected)<0) {
            const u32 duplicate=expected-segment.sequence;
            if(duplicate<segment.payload_size) {
                segment.payload+=duplicate;segment.payload_size-=duplicate;segment.sequence=expected;
            } else if(fin&&duplicate==segment.payload_size) {
                segment.payload_size=0;segment.sequence=expected;
            } else {
                (void)transmit_tcp_connection_ack(*connection);return Status::Success;
            }
        }
        if(segment.sequence==expected) {
            const u16 receive_window=current_tcp_receive_window(*connection);
            if(segment.payload_size>receive_window) { (void)transmit_tcp_connection_ack(*connection); return Status::Success; }
            if(segment.payload_size) {
                connection->remote_sequence+=static_cast<u32>(segment.payload_size);
                debug_marker("ZENITH_TCP_PAYLOAD\\n");
                if(connection->handler)
                    connection->handler(connection->local_port,ip.source,segment.source_port,
                                         segment.payload,static_cast<u16>(segment.payload_size),connection->context);
            }
            // Drain any previously buffered segment that now starts at RCV.NXT.
            for(u32 drained=0;drained<kTcpMaximumReordered;++drained) {
                TcpReorderedSegment* ready=nullptr;
                for(auto& pending:connection->reordered)
                    if(pending.valid&&pending.sequence==connection->remote_sequence) { ready=&pending; break; }
                if(!ready) break;
                connection->remote_sequence+=ready->payload_size;
                if(connection->handler)
                    connection->handler(connection->local_port,ip.source,segment.source_port,
                                        ready->payload,ready->payload_size,connection->context);
                ready->valid=false;
            }
            if(fin) { ++connection->remote_sequence; connection->remote_fin_received=true; if(connection->close_handler) connection->close_handler(connection->window_context); if(connection->state==TcpConnectionState::Established) connection->state=TcpConnectionState::CloseWait; else if(connection->state==TcpConnectionState::FinWait1) connection->state=TcpConnectionState::Closing; else if(connection->state==TcpConnectionState::FinWait2) connection->state=TcpConnectionState::TimeWait; connection->state_since=zenith_interrupt_timer_ticks(); (void)transmit_tcp_connection_ack(*connection); return Status::Success; }
        } else if(static_cast<i32>(segment.sequence-expected)>0&&
                  static_cast<u32>(segment.sequence-expected)<=kTcpReceiveWindow&&
                  segment.payload_size&&!fin&&static_cast<u32>(segment.sequence-expected)+segment.payload_size<=current_tcp_receive_window(*connection)) {
            bool stored=false;
            for(auto& pending:connection->reordered) {
                if(pending.valid&&pending.sequence==segment.sequence) { stored=true; break; }
                if(!pending.valid) {
                    pending.valid=true;
                    pending.sequence=segment.sequence;
                    pending.payload_size=static_cast<u16>(segment.payload_size);
                    for(u16 i=0;i<pending.payload_size;++i) pending.payload[i]=segment.payload[i];
                    stored=true;
                    break;
                }
            }
            (void)stored;
        }
        (void)transmit_tcp_connection_ack(*connection);
    }
    return Status::Success;
}

Status handle_tcp_ipv6(const EthernetFrame& ethernet,const Ipv6Packet& ip) {
    if(!verify_tcp_ipv6_checksum(ip.source,ip.destination,ip.payload,ip.payload_size)) {
        ++counters.tcp_checksum_errors;++counters.frames_dropped;
        return Status::Unsupported;
    }
    TcpSegment segment{};
    TcpOptions tcp_options{};
    if(parse_tcp(ip.payload,ip.payload_size,&segment)!=StackStatus::Success||segment.payload_size>1460||
       parse_tcp_options(segment.options,segment.options_size,&tcp_options)!=StackStatus::Success) {
        ++counters.frames_dropped;return Status::Unsupported;
    }
    ++counters.tcp_segments_received;
    MacAddress peer{};for(u32 i=0;i<6;++i)peer.bytes[i]=ethernet.source[i];
    TcpConnection* connection=find_tcp_connection_ipv6(ip.source,segment.destination_port,segment.source_port);
    const bool syn=(segment.flags&0x02U)!=0;
    const bool ack=(segment.flags&0x10U)!=0;
    const bool fin=(segment.flags&0x01U)!=0;
    const bool rst=(segment.flags&0x04U)!=0;
    if(rst) { if(connection)*connection={}; return Status::Success; }
    if(!connection) {
        if(!syn||ack) return Status::Unsupported;
        TcpListener6* listener=nullptr;
        for(auto& item:tcp6_listeners)
            if(item.handler&&item.port==segment.destination_port) { listener=&item;break; }
        if(!listener) {
            (void)transmit_tcp_ipv6(ip.destination,ip.source,peer,segment.destination_port,segment.source_port,
                                    0,segment.sequence+1,0x14,nullptr,0);
            return Status::Unsupported;
        }
        for(auto& item:tcp_connections)
            if(item.state==TcpConnectionState::Closed) { connection=&item;break; }
        if(!connection) return Status::DeviceError;
        *connection={};
        connection->state=TcpConnectionState::SynReceived;
        connection->ipv6=true;
        for(u32 i=0;i<16;++i) { connection->remote_ipv6[i]=ip.source[i];connection->local_ipv6[i]=ip.destination[i]; }
        connection->remote_mac=peer;
        connection->local_port=segment.destination_port;
        connection->remote_port=segment.source_port;
        connection->local_sequence=read_timestamp();
        connection->remote_sequence=segment.sequence+1;
        connection->peer_window=segment.window;
        connection->peer_mss=tcp_options.has_mss?
            (tcp_options.maximum_segment_size<1460U?tcp_options.maximum_segment_size:1460U):1220U;
        connection->window_scaling_negotiated=tcp_options.has_window_scale;
        connection->peer_window_scale=connection->window_scaling_negotiated?tcp_options.window_scale:0;
        connection->sack_negotiated=tcp_options.sack_permitted;
        connection->timestamps_negotiated=tcp_options.has_timestamps;
        connection->peer_timestamp=tcp_options.has_timestamps?tcp_options.timestamp_value:0;
        connection->congestion_window=5840U;
        connection->slow_start_threshold=65535U;
        connection->last_acknowledgement=connection->local_sequence;
        connection->retransmission_timeout=50U;
        connection->handler6=listener->handler; connection->accept_handler6=listener->accept_handler;
        connection->window_handler=listener->window_handler; connection->close_handler=listener->close_handler;
        connection->window_context=listener->context; connection->last_advertised_window=current_tcp_receive_window(*connection);
        connection->context=listener->context;
        if(transmit_tcp_connection(*connection,connection->local_sequence,
                                   connection->remote_sequence,0x12,nullptr,0)!=Status::Success||
           !remember_tcp_transmission(*connection,connection->local_sequence,1,0x12,nullptr,0)) {
            *connection={};return Status::DeviceError;
        }
        ++connection->local_sequence;
        return Status::Success;
    }
    connection->remote_mac=peer;
    if(connection->state==TcpConnectionState::SynSent) {
        if(!syn||!ack||segment.acknowledgement!=connection->local_sequence)
            return Status::Unsupported;
        connection->remote_sequence=segment.sequence+1U;
        connection->peer_window=segment.window;
        connection->peer_mss=tcp_options.has_mss?
            (tcp_options.maximum_segment_size<1460U?tcp_options.maximum_segment_size:1460U):1220U;
        connection->window_scaling_negotiated=tcp_options.has_window_scale;
        connection->peer_window_scale=connection->window_scaling_negotiated?tcp_options.window_scale:0;
        connection->sack_negotiated=tcp_options.sack_permitted;
        connection->timestamps_negotiated=tcp_options.has_timestamps;
        connection->peer_timestamp=tcp_options.has_timestamps?tcp_options.timestamp_value:0;
        (void)acknowledge_tcp_transmissions(*connection,segment.acknowledgement);
        connection->last_acknowledgement=segment.acknowledgement;
        connection->state=TcpConnectionState::Established;
        if(connection->connect_handler6)
            connection->connect_handler6(connection->local_port,connection->remote_ipv6,
                                         connection->remote_port,connection->context);
        (void)transmit_tcp_connection_ack(*connection);
        return Status::Success;
    }
    if(connection->state==TcpConnectionState::SynReceived) {
        if(syn) {
            (void)transmit_tcp_connection(*connection,connection->local_sequence-1,
                                          connection->remote_sequence,0x12,nullptr,0);
            return Status::Success;
        }
        if(!ack||segment.acknowledgement!=connection->local_sequence||
           segment.sequence!=connection->remote_sequence) return Status::Unsupported;
        connection->peer_window=static_cast<u32>(segment.window) <<
            (connection->window_scaling_negotiated?connection->peer_window_scale:0);
        (void)acknowledge_tcp_transmissions(*connection,segment.acknowledgement);
        connection->last_acknowledgement=segment.acknowledgement;
        connection->state=TcpConnectionState::Established;
        ++counters.tcp_connections_accepted;
        if(connection->accept_handler6)
            connection->accept_handler6(connection->local_port,connection->remote_ipv6,
                                         connection->remote_port,connection->context);
        return Status::Success;
    }
    if(connection->state!=TcpConnectionState::Established&&connection->state!=TcpConnectionState::FinWait1&&connection->state!=TcpConnectionState::FinWait2&&connection->state!=TcpConnectionState::Closing&&connection->state!=TcpConnectionState::CloseWait&&connection->state!=TcpConnectionState::LastAck&&connection->state!=TcpConnectionState::TimeWait) return Status::Unsupported;
    if(connection->timestamps_negotiated&&tcp_options.has_timestamps)
        connection->peer_timestamp=tcp_options.timestamp_value;
    if(ack) {
        if(static_cast<i32>(segment.acknowledgement-connection->local_sequence)>0) {
            if(!connection->persist_probe_active||
               segment.acknowledgement!=connection->local_sequence+1U)
                return Status::Unsupported;
            ++connection->local_sequence;
            if(connection->pending_offset<connection->pending_size) ++connection->pending_offset;
            connection->persist_probe_active=false;
            if(connection->pending_offset==connection->pending_size) {
                connection->pending_offset=0;connection->pending_size=0;
            }
        }
        if(segment.window) connection->persist_probe_active=false;
        connection->peer_window=static_cast<u32>(segment.window) <<
            (connection->window_scaling_negotiated?connection->peer_window_scale:0);
        apply_tcp_sack(*connection,tcp_options);
        if(segment.acknowledgement==connection->last_acknowledgement) {
            ++connection->duplicate_ack_count;
            if(connection->duplicate_ack_count==3) {
                connection->slow_start_threshold=connection->congestion_window/2U;
                if(connection->slow_start_threshold<2920U)connection->slow_start_threshold=2920U;
                connection->congestion_window=connection->slow_start_threshold+4380U;
                fast_retransmit(*connection);
            }
        } else if(static_cast<i32>(segment.acknowledgement-connection->last_acknowledgement)>0) {
            const u32 newly_acked=acknowledge_tcp_transmissions(*connection,segment.acknowledgement);
            if(connection->local_fin_acked) { if(connection->state==TcpConnectionState::FinWait1) connection->state=TcpConnectionState::FinWait2; else if(connection->state==TcpConnectionState::Closing) connection->state=TcpConnectionState::TimeWait; else if(connection->state==TcpConnectionState::LastAck) connection->state=TcpConnectionState::Closed; connection->state_since=zenith_interrupt_timer_ticks(); connection->local_fin_acked=false; }
            connection->last_acknowledgement=segment.acknowledgement;
            connection->duplicate_ack_count=0;
            connection->retransmission_timeout=50U;
            if(newly_acked) {
                if(connection->congestion_window<connection->slow_start_threshold)
                    connection->congestion_window+=newly_acked;
                else {
                    const u32 increase=(1460U*newly_acked)/connection->congestion_window;
                    connection->congestion_window+=increase?increase:1U;
                }
            }
        }
    }
    if(segment.payload_size||fin) {
        const u32 expected=connection->remote_sequence;
        if(fin&&connection->remote_fin_received&&
           segment.sequence+static_cast<u32>(segment.payload_size)+1U==expected) {
            if(connection->state==TcpConnectionState::TimeWait)
                connection->state_since=zenith_interrupt_timer_ticks();
            (void)transmit_tcp_connection_ack(*connection);return Status::Success;
        }
        if(connection->remote_fin_received&&segment.payload_size) {
            (void)transmit_tcp_connection_ack(*connection);return Status::Success;
        }
        if(static_cast<i32>(segment.sequence-expected)<0) {
            const u32 duplicate=expected-segment.sequence;
            if(duplicate<segment.payload_size) {
                segment.payload+=duplicate;segment.payload_size-=duplicate;segment.sequence=expected;
            } else if(fin&&duplicate==segment.payload_size) {
                segment.payload_size=0;segment.sequence=expected;
            } else {
                (void)transmit_tcp_connection_ack(*connection);return Status::Success;
            }
        }
        if(segment.sequence==expected) {
            const u16 receive_window=current_tcp_receive_window(*connection);
            if(segment.payload_size>receive_window) { (void)transmit_tcp_connection_ack(*connection); return Status::Success; }
            if(segment.payload_size) {
                connection->remote_sequence+=static_cast<u32>(segment.payload_size);
                if(connection->handler6)
                    connection->handler6(connection->local_port,ip.source,segment.source_port,
                                          segment.payload,static_cast<u16>(segment.payload_size),connection->context);
            }
            for(u32 drained=0;drained<kTcpMaximumReordered;++drained) {
                TcpReorderedSegment* ready=nullptr;
                for(auto& pending:connection->reordered)
                    if(pending.valid&&pending.sequence==connection->remote_sequence) { ready=&pending;break; }
                if(!ready)break;
                connection->remote_sequence+=ready->payload_size;
                if(connection->handler6)
                    connection->handler6(connection->local_port,ip.source,segment.source_port,
                                          ready->payload,ready->payload_size,connection->context);
                ready->valid=false;
            }
            if(fin) { ++connection->remote_sequence; connection->remote_fin_received=true; if(connection->close_handler) connection->close_handler(connection->window_context); if(connection->state==TcpConnectionState::Established) connection->state=TcpConnectionState::CloseWait; else if(connection->state==TcpConnectionState::FinWait1) connection->state=TcpConnectionState::Closing; else if(connection->state==TcpConnectionState::FinWait2) connection->state=TcpConnectionState::TimeWait; connection->state_since=zenith_interrupt_timer_ticks(); (void)transmit_tcp_connection_ack(*connection); return Status::Success; }
        } else if(static_cast<i32>(segment.sequence-expected)>0&&
                  static_cast<u32>(segment.sequence-expected)<=kTcpReceiveWindow&&
                  segment.payload_size&&segment.payload_size<=current_tcp_receive_window(*connection)) {
            for(auto& pending:connection->reordered) {
                if(pending.valid&&pending.sequence==segment.sequence) break;
                if(!pending.valid) {
                    pending.valid=true;pending.sequence=segment.sequence;
                    pending.payload_size=static_cast<u16>(segment.payload_size);
                    for(u16 i=0;i<pending.payload_size;++i)pending.payload[i]=segment.payload[i];
                    break;
                }
            }
        }
        (void)transmit_tcp_connection_ack(*connection);
    }
    return Status::Success;
}

Status transmit_udp(u32 source_ip, u32 destination_ip, const MacAddress& destination_mac,
                    u16 source_port, u16 destination_port, const void* payload, u16 payload_size) {
    if ((!payload && payload_size) || payload_size > 1472) return Status::InvalidArgument;
    u8 output[14 + 20 + 8 + 1472]{};
    for (u32 i=0;i<6;++i) { output[i]=destination_mac.bytes[i]; output[6+i]=local_mac.bytes[i]; }
    put16(output+12,0x0800);
    u8* ip=output+14;
    u8* udp=ip+20;
    put16(udp,source_port); put16(udp+2,destination_port);
    put16(udp+4,static_cast<u16>(8+payload_size)); put16(udp+6,0);
    const auto* input=static_cast<const u8*>(payload);
    for(u16 i=0;i<payload_size;++i) udp[8+i]=input[i];
    ip[0]=0x45; put16(ip+2,static_cast<u16>(20+8+payload_size));
    put16(ip+4,ip_identification++); put16(ip+6,0x4000);
    ip[8]=64; ip[9]=17; put32(ip+12,source_ip); put32(ip+16,destination_ip);
    put16(ip+10,checksum(ip,20));
    const u16 frame_size=static_cast<u16>(14+20+8+payload_size);
    if(drivers::network::e1000::send(output,frame_size)!=drivers::network::e1000::Status::Success)
        return Status::DeviceError;
    ++counters.frames_sent; ++counters.udp_datagrams_sent;
    return Status::Success;
}
bool parse_dhcp_options(const u8* packet,u64 size,u8* message_type,u32* server_id,u32* subnet_mask,u32* router) {
    if(!packet||size<240||packet[236]!=0x63||packet[237]!=0x82||
       packet[238]!=0x53||packet[239]!=0x63) return false;
    *message_type=0; *server_id=0;if(subnet_mask)*subnet_mask=0;if(router)*router=0;
    u64 offset=240;
    while(offset<size) {
        const u8 code=packet[offset++];
        if(code==255) return true;
        if(code==0) continue;
        if(offset>=size) return false;
        const u8 length=packet[offset++];
        if(length>size-offset) return false;
        if(code==53&&length==1) *message_type=packet[offset];
        if(code==54&&length==4) *server_id=read_be32(packet+offset);
        if(code==1&&length==4&&subnet_mask) *subnet_mask=read_be32(packet+offset);
        if(code==3&&length>=4&&router) *router=read_be32(packet+offset);
        offset+=length;
    }
    return false;
}
Status send_dhcp_request(u32 requested_ip,u32 server_id) {
    u8 packet[300]{};
    packet[0]=1; packet[1]=1; packet[2]=6;
    put32(packet+4,kDhcpXid); packet[10]=0x80;
    for(u32 i=0;i<6;++i) packet[28+i]=local_mac.bytes[i];
    packet[236]=0x63; packet[237]=0x82; packet[238]=0x53; packet[239]=0x63;
    u32 offset=240;
    packet[offset++]=53; packet[offset++]=1; packet[offset++]=3;
    packet[offset++]=50; packet[offset++]=4; put32(packet+offset,requested_ip); offset+=4;
    if(server_id) { packet[offset++]=54; packet[offset++]=4; put32(packet+offset,server_id); offset+=4; }
    packet[offset++]=55; packet[offset++]=4; packet[offset++]=1; packet[offset++]=3;
    packet[offset++]=6; packet[offset++]=15;
    packet[offset++]=61; packet[offset++]=7; packet[offset++]=1;
    for(u32 i=0;i<6;++i) packet[offset++]=local_mac.bytes[i];
    packet[offset++]=255;
    MacAddress broadcast{}; for(u32 i=0;i<6;++i) broadcast.bytes[i]=0xFF;
    const Status status=transmit_udp(0,0xFFFFFFFFU,broadcast,68,67,packet,static_cast<u16>(offset));
    if(status==Status::Success) dhcp_status=DhcpState::RequestSent;
    return status;
}
Status handle_dhcp(const Ipv4Packet& ip,const UdpDatagram& udp) {
    if(udp.source_port!=67||udp.destination_port!=68||udp.payload_size<240) return Status::Unsupported;
    const auto* packet=udp.payload;
    if(packet[0]!=2||read_be32(packet+4)!=kDhcpXid||
       packet[236]!=0x63||packet[237]!=0x82||packet[238]!=0x53||packet[239]!=0x63)
        return Status::Unsupported;
    u8 message=0;u32 server_id=0,subnet_mask=0,router=0;
    if(!parse_dhcp_options(packet,udp.payload_size,&message,&server_id,&subnet_mask,&router))
        return Status::Unsupported;
    const u32 offered_ip=read_be32(packet+16);
    if(message==2 && dhcp_status==DhcpState::DiscoverSent) {
        ++counters.dhcp_offers;
        if(subnet_mask) dhcp_subnet_mask=subnet_mask;
        if(router) dhcp_router=router;
        return send_dhcp_request(offered_ip,server_id);
    }
    if(message==5 && dhcp_status==DhcpState::RequestSent && offered_ip) {
        local_ipv4=offered_ip;
        if(subnet_mask) dhcp_subnet_mask=subnet_mask;
        if(router) dhcp_router=router;
        if(!dhcp_subnet_mask) dhcp_subnet_mask=0xFFFFFF00U;
        (void)add_ipv4_route(local_ipv4&dhcp_subnet_mask,dhcp_subnet_mask,0,10);
        if(dhcp_router) (void)add_ipv4_route(0,0,dhcp_router,100);
        ++counters.dhcp_acks;dhcp_status=DhcpState::Bound;
        (void)ip;
        return Status::Success;
    }
    if(message==6) { dhcp_status=DhcpState::Failed; return Status::DeviceError; }
    return Status::Unsupported;
}
Status handle_udp(const Ipv4Packet& ip) {
    UdpDatagram udp{};
    if(parse_udp(ip.payload,ip.payload_size,&udp)!=zenith::network::Status::Success ||
       !verify_udp_ipv4_checksum(ip.source,ip.destination,ip.payload,ip.payload_size)) {
        ++counters.frames_dropped; return Status::Unsupported;
    }
    ++counters.udp_datagrams_received;
    if(udp.destination_port==68 && udp.source_port==67)
        return handle_dhcp(ip,udp);
    if(ip.destination!=local_ipv4 && ip.destination!=0xFFFFFFFFU) {
        ++counters.frames_dropped; return Status::Unsupported;
    }
    for(u32 i=0;i<32;++i) {
        if(udp_bindings[i].handler&&udp_bindings[i].port==udp.destination_port) {
            udp_bindings[i].handler(ip.source,udp.source_port,udp.payload,
                                    static_cast<u16>(udp.payload_size),udp_bindings[i].context);
            return Status::Success;
        }
    }
    return Status::Unsupported;
}
Status handle_frame(const u8* bytes, u16 length) {
    EthernetFrame ethernet{};
    if (parse_ethernet(bytes, length, &ethernet) != zenith::network::Status::Success) {
        ++counters.frames_dropped; return Status::Unsupported;
    }
    if (ethernet.ether_type == 0x0806) {
        ArpIpv4Packet arp{};
        if(parse_arp_ipv4(ethernet.payload,ethernet.payload_size,&arp)!=StackStatus::Success||
           (arp.operation!=1&&arp.operation!=2)) {
            ++counters.frames_dropped;return Status::Unsupported;
        }
        remember_arp(arp.sender_ipv4,arp.sender_mac);
        if(arp.operation==2) return Status::Success;
        if(arp.target_ipv4!=local_ipv4||
           (!same_mac(ethernet.destination,local_mac)&&!broadcast_mac(ethernet.destination))) {
            ++counters.frames_dropped;return Status::Unsupported;
        }
        return transmit_arp_reply(ethernet,arp);
    }
    if (ethernet.ether_type == 0x86DD) return handle_ipv6(ethernet);
    if (ethernet.ether_type == 0x0800) {
        Ipv4Packet ip{};
        if (parse_ipv4(ethernet.payload, ethernet.payload_size, true, &ip) != zenith::network::Status::Success) {
            ++counters.frames_dropped; return Status::Unsupported;
        }
        if (ip.protocol == 17) return handle_udp(ip);
        if (ip.protocol == 6) return handle_tcp(ethernet,ip);
        if (ip.destination != local_ipv4 || ip.protocol != 1) {
            ++counters.frames_dropped; return Status::Unsupported;
        }
        Icmpv4Message icmp{};
        if (parse_icmpv4(ip.payload, ip.payload_size, &icmp) != StackStatus::Success ||
            icmp.type != 8 || icmp.code != 0) {
            ++counters.frames_dropped; return Status::Unsupported;
        }
        return transmit_icmp_reply(ethernet, ip, icmp);
    }
    ++counters.frames_dropped;
    return Status::Unsupported;
}
}

Status add_ipv4_route(u32 network,u32 mask,u32 gateway,u16 metric) {
    zenith::kernel::synchronization::LockGuard guard(route_lock);
    bool saw_zero=false;
    for(i32 bit=31;bit>=0;--bit) {
        const bool set=(mask&(1U<<bit))!=0;
        if(!set) saw_zero=true;
        else if(saw_zero) return Status::InvalidArgument;
    }
    network&=mask;
    for(auto& route:ipv4_routes) {
        if(route.valid&&route.mask==mask&&route.network==network) {
            if(metric<=route.metric) route={network,mask,gateway,metric,true};
            return Status::Success;
        }
    }
    for(auto& route:ipv4_routes) if(!route.valid) {
        route={network,mask,gateway,metric,true};
        return Status::Success;
    }
    return Status::DeviceError;
}
bool lookup_ipv4_route(u32 destination,u32* next_hop) {
    if(!destination||!next_hop) return false;
    zenith::kernel::synchronization::LockGuard guard(route_lock);
    const Ipv4Route* best=nullptr;u32 best_bits=0;
    for(const auto& route:ipv4_routes) {
        if(!route.valid||(destination&route.mask)!=route.network) continue;
        u32 bits=0;for(u32 mask=route.mask;mask;mask>>=1) bits+=mask&1U;
        if(!best||bits>best_bits||(bits==best_bits&&route.metric<best->metric)) {
            best=&route;best_bits=bits;
        }
    }
    *next_hop=best&&best->gateway?best->gateway:destination;
    return true;
}
Status add_ipv6_route_expiring(const u8 prefix[16],u8 prefix_length,const u8 gateway[16],
                               u16 metric,u64 expires_at);
Status add_ipv6_route(const u8 prefix[16],u8 prefix_length,const u8 gateway[16],u16 metric) {
    return add_ipv6_route_expiring(prefix,prefix_length,gateway,metric,0);
}
Status add_ipv6_route_expiring(const u8 prefix[16],u8 prefix_length,const u8 gateway[16],
                               u16 metric,u64 expires_at) {
    if(!prefix||!gateway||prefix_length>128) return Status::InvalidArgument;
    zenith::kernel::synchronization::LockGuard guard(route_lock);
    Ipv6Route candidate{};candidate.prefix_length=prefix_length;candidate.metric=metric;
    candidate.expires_at=expires_at;candidate.valid=true;
    for(u32 i=0;i<16;++i) { candidate.prefix[i]=prefix[i];candidate.gateway[i]=gateway[i]; }
    const u32 full=prefix_length/8U;const u8 remaining=prefix_length%8U;
    if(remaining) candidate.prefix[full]&=static_cast<u8>(0xFFU<<(8U-remaining));
    for(u32 i=full+(remaining?1U:0U);i<16;++i) candidate.prefix[i]=0;
    for(auto& route:ipv6_routes) {
        if(route.valid&&route.prefix_length==prefix_length&&equal_ipv6(route.prefix,candidate.prefix)) {
            if(metric<=route.metric) route=candidate;
            return Status::Success;
        }
    }
    for(auto& route:ipv6_routes) if(!route.valid) {
        route=candidate;
        return Status::Success;
    }
    return Status::DeviceError;
}
void remove_ipv6_route(const u8 prefix[16],u8 prefix_length,const u8 gateway[16]) {
    if(!prefix||!gateway) return;
    zenith::kernel::synchronization::LockGuard guard(route_lock);
    u8 normalized[16]{};for(u32 i=0;i<16;++i) normalized[i]=prefix[i];
    const u32 full=prefix_length/8U;const u8 remaining=prefix_length%8U;
    if(remaining) normalized[full]&=static_cast<u8>(0xFFU<<(8U-remaining));
    for(u32 i=full+(remaining?1U:0U);i<16;++i) normalized[i]=0;
    for(auto& route:ipv6_routes)
        if(route.valid&&route.prefix_length==prefix_length&&
           equal_ipv6(route.prefix,normalized)&&equal_ipv6(route.gateway,gateway))
            route.valid=false;
}
bool lookup_ipv6_route(const u8 destination[16],u8 next_hop[16]) {
    if(!destination||!next_hop) return false;
    zenith::kernel::synchronization::LockGuard guard(route_lock);
    const Ipv6Route* best=nullptr;
    const u64 now=zenith_interrupt_timer_ticks();
    for(auto& route:ipv6_routes) {
        if(!route.valid) continue;
        if(route.expires_at&&now>=route.expires_at) { route.valid=false;continue; }
        const u32 full=route.prefix_length/8U;const u8 remaining=route.prefix_length%8U;
        bool match=true;
        for(u32 i=0;i<full;++i) if(destination[i]!=route.prefix[i]) match=false;
        if(remaining&&((destination[full]^route.prefix[full])&
             static_cast<u8>(0xFFU<<(8U-remaining)))) match=false;
        if(!match) continue;
        if(!best||route.prefix_length>best->prefix_length||
           (route.prefix_length==best->prefix_length&&route.metric<best->metric)) best=&route;
    }
    if(!best||zero_ipv6(best->gateway)) {
        for(u32 i=0;i<16;++i) next_hop[i]=destination[i];
    } else {
        for(u32 i=0;i<16;++i) next_hop[i]=best->gateway[i];
    }
    return true;
}
bool initialize(u32 ipv4) {
    if (active || !ipv4 || !drivers::network::e1000::ready()) return false;
    u8 address[6]{};
    if (!drivers::network::e1000::mac_address(address)) return false;
    for (u32 i = 0; i < 6; ++i) local_mac.bytes[i] = address[i];
    local_ipv4 = ipv4;
    counters = {};
    { zenith::kernel::synchronization::LockGuard guard(route_lock);
      for(auto& route:ipv4_routes) route={};
      for(auto& route:ipv6_routes) route={};
    }
    { zenith::kernel::synchronization::LockGuard guard(arp_lock);
      for(auto& entry:arp_cache) entry={};
      arp_cursor=0;
    }
    for(u32 i=0;i<32;++i) udp_bindings[i]={};
    for(u32 i=0;i<32;++i) udp6_bindings[i]={};
    for(u32 i=0;i<16;++i) local_ipv6[i]=0;
    { zenith::kernel::synchronization::LockGuard guard(neighbor_lock); for(auto& entry:neighbor_cache) entry={}; neighbor_cursor=0; }
    local_ipv6[0]=0xFE; local_ipv6[1]=0x80;
    local_ipv6[8]=static_cast<u8>(local_mac.bytes[0]^0x02U);
    local_ipv6[9]=local_mac.bytes[1]; local_ipv6[10]=local_mac.bytes[2];
    local_ipv6[11]=0xFF; local_ipv6[12]=0xFE;
    local_ipv6[13]=local_mac.bytes[3]; local_ipv6[14]=local_mac.bytes[4];
    local_ipv6[15]=local_mac.bytes[5];
    ipv6_configured=true;
    slaac_pending=false;slaac_configured=false;slaac_duplicate=false;slaac_deprecated=false;
    slaac_dad_deadline=slaac_valid_until=slaac_preferred_until=0;
    for(u32 i=0;i<16;++i) { slaac_ipv6[i]=0;manual_ipv6[i]=0; }
    manual_ipv6_configured=false;
    for(auto& item:tcp_listeners) item={};
    for(auto& item:tcp6_listeners) item={};
    for(auto& item:tcp_connections) item={};
    dhcp_status=DhcpState::Disabled;dhcp_subnet_mask=0xFFFFFF00U;dhcp_router=0;
    active = true;
    return true;
}
bool ready() { return active; }

Status configure_ipv6(const u8 address[16]) {
    if(!active) return Status::NotInitialized;
    if(!address||zero_ipv6(address)||multicast_ipv6(address)) return Status::InvalidArgument;
    if(link_local_ipv6(address)) {
        for(u32 i=0;i<16;++i) local_ipv6[i]=address[i];
    } else {
        for(u32 i=0;i<16;++i) manual_ipv6[i]=address[i];
        manual_ipv6_configured=true;
    }
    ipv6_configured=true;return Status::Success;
}
bool ipv6_ready() { return active&&ipv6_configured; }
bool ipv6_neighbor_mac(const u8 address[16],MacAddress* output) {
    if(!address||!output) return false;
    zenith::kernel::synchronization::LockGuard guard(neighbor_lock);
    for(const auto& entry:neighbor_cache) if(entry.valid&&equal_ipv6(entry.address,address)) {
        *output=entry.mac; return true;
    }
    return false;
}
Status bind_udp_ipv6(u16 port,UdpIpv6Handler handler,void* context) {
    if(!active) return Status::NotInitialized;
    if(!ipv6_configured) return Status::Unsupported;
    if(!port||!handler) return Status::InvalidArgument;
    for(u32 i=0;i<8;++i)
        if(udp6_bindings[i].handler&&udp6_bindings[i].port==port) return Status::InvalidArgument;
    for(u32 i=0;i<32;++i) if(!udp6_bindings[i].handler) {
        udp6_bindings[i]={port,handler,context}; return Status::Success;
    }
    return Status::DeviceError;
}
Status send_udp_ipv6(const u8 destination[16],const MacAddress& destination_mac,
                     u16 source_port,u16 destination_port,const void* payload,u16 size) {
    if(!active) return Status::NotInitialized;
    if(!ipv6_configured) return Status::Unsupported;
    if(!destination||!source_port||!destination_port||(!payload&&size)||size>1452)
        return Status::InvalidArgument;
    u8 datagram[8+1452]{};
    put16(datagram,source_port); put16(datagram+2,destination_port);
    put16(datagram+4,static_cast<u16>(8+size));
    const auto* input=static_cast<const u8*>(payload);
    for(u16 i=0;i<size;++i) datagram[8+i]=input[i];
    const u8* source_ipv6=select_ipv6_source(destination);
    u16 sum=checksum_ipv6_transport(source_ipv6,destination,datagram,8U+size,17);
    if(!sum) sum=0xFFFF;
    put16(datagram+6,sum);
    const Status result=transmit_ipv6_from(source_ipv6,destination,destination_mac,17,datagram,static_cast<u16>(8+size));
    if(result==Status::Success) ++counters.udp_datagrams_sent;
    return result;
}

Status resolve_ipv6_neighbor(const u8 destination[16]) {
    if(!active) return Status::NotInitialized;
    if(!ipv6_configured) return Status::Unsupported;
    if(!destination||zero_ipv6(destination)||multicast_ipv6(destination)) return Status::InvalidArgument;
    u8 next_hop[16]{};
    (void)lookup_ipv6_route(destination,next_hop);
    const u64 now=zenith_interrupt_timer_ticks();
    bool send_probe=false;
    bool probe_exhausted=false;
    {
        zenith::kernel::synchronization::LockGuard guard(neighbor_lock);
        for(auto& entry:neighbor_cache) {
            if(!entry.valid||!equal_ipv6(entry.address,next_hop)) continue;
            const u64 age=now-entry.updated_at;
            if(age>=kNeighborCacheLifetimeTicks) {
                entry.valid=false;
                entry.state=NeighborState::Invalid;
                break;
            }
            if(entry.state==NeighborState::Reachable&&age<kNeighborReachableTicks)
                return Status::Success;
            if(entry.state==NeighborState::Reachable) entry.state=NeighborState::Stale;
            if(entry.state==NeighborState::Probe&&now-entry.probe_at<kNeighborProbeIntervalTicks)
                return Status::Pending;
            if(entry.probes>=kNeighborMaximumProbes) {
                entry.valid=false;
                entry.state=NeighborState::Invalid;
                probe_exhausted=true;
                break;
            }
            entry.state=NeighborState::Probe;
            entry.probe_at=now;
            ++entry.probes;
            send_probe=true;
            break;
        }
    }
    if(probe_exhausted) return Status::DeviceError;
    u8 solicited[16]={0xFF,0x02,0,0,0,0,0,0,0,0,0,1,0xFF,
                      next_hop[13],next_hop[14],next_hop[15]};
    MacAddress multicast_mac{{0x33,0x33,0xFF,destination[13],destination[14],destination[15]}};
    u8 solicitation[32]{};
    solicitation[0]=135;
    for(u32 i=0;i<16;++i) solicitation[8+i]=next_hop[i];
    solicitation[24]=1; solicitation[25]=1;
    for(u32 i=0;i<6;++i) solicitation[26+i]=local_mac.bytes[i];
    put16(solicitation+2,checksum_ipv6_transport(local_ipv6,solicited,
                                                  solicitation,sizeof(solicitation),58));
    const Status result=transmit_ipv6(solicited,multicast_mac,58,solicitation,
                                      sizeof(solicitation),255);
    if(result!=Status::Success) {
        if(send_probe) {
            zenith::kernel::synchronization::LockGuard guard(neighbor_lock);
            for(auto& entry:neighbor_cache)
                if(entry.valid&&equal_ipv6(entry.address,destination)&&entry.state==NeighborState::Probe) {
                    entry.state=NeighborState::Stale;
                    if(entry.probes) --entry.probes;
                    break;
                }
        }
        return result;
    }
    return Status::Pending;
}
Status send_udp_ipv6_auto(const u8 destination[16],u16 source_port,u16 destination_port,
                          const void* payload,u16 size) {
    if(!destination) return Status::InvalidArgument;
    MacAddress mac{};
    if(multicast_ipv6(destination)) {
        mac.bytes[0]=0x33; mac.bytes[1]=0x33;
        for(u32 i=0;i<4;++i) mac.bytes[2+i]=destination[12+i];
        return send_udp_ipv6(destination,mac,source_port,destination_port,payload,size);
    }
    u8 next_hop[16]{};(void)lookup_ipv6_route(destination,next_hop);
    const Status neighbor=resolve_ipv6_neighbor(destination);
    if(neighbor!=Status::Success) return neighbor;
    if(!ipv6_neighbor_mac(next_hop,&mac)) return Status::Pending;
    return send_udp_ipv6(destination,mac,source_port,destination_port,payload,size);
}
u32 ipv4_address() { return local_ipv4; }
MacAddress mac_address() { return local_mac; }
Statistics statistics() { return counters; }
Status bind_udp(u16 port,UdpHandler handler,void* context) {
    if(!active) return Status::NotInitialized;
    if(!port||!handler) return Status::InvalidArgument;
    for(u32 i=0;i<32;++i) if(udp_bindings[i].handler&&udp_bindings[i].port==port) return Status::InvalidArgument;
    for(u32 i=0;i<32;++i) if(!udp_bindings[i].handler) { udp_bindings[i]={port,handler,context}; return Status::Success; }
    return Status::DeviceError;
}
Status unbind_udp(u16 port,void* context) {
    if(!active||!port) return Status::InvalidArgument;
    for(auto& binding:udp_bindings)
        if(binding.handler&&binding.port==port&&binding.context==context) { binding={};return Status::Success; }
    return Status::Unsupported;
}
Status unbind_udp_ipv6(u16 port,void* context) {
    if(!active||!port) return Status::InvalidArgument;
    for(auto& binding:udp6_bindings)
        if(binding.handler&&binding.port==port&&binding.context==context) { binding={};return Status::Success; }
    return Status::Unsupported;
}
Status send_udp(u32 destination,const MacAddress& mac,u16 source_port,u16 destination_port,
                const void* payload,u16 size) {
    if(!active) return Status::NotInitialized;
    if(!destination||!source_port||!destination_port||(!payload&&size)) return Status::InvalidArgument;
    return transmit_udp(local_ipv4,destination,mac,source_port,destination_port,payload,size);
}

Status resolve_ipv4_neighbor(u32 destination,MacAddress* output) {
    if(!active) return Status::NotInitialized;
    if(!destination||!output) return Status::InvalidArgument;
    u32 next_hop=destination;
    (void)lookup_ipv4_route(destination,&next_hop);
    if(arp_lookup(next_hop,output)) return Status::Success;
    const Status sent=transmit_arp_request(next_hop);
    return sent==Status::Success?Status::Pending:sent;
}
Status send_udp_auto(u32 destination,u16 source_port,u16 destination_port,
                     const void* payload,u16 size) {
    if(!active) return Status::NotInitialized;
    if(!destination||!source_port||!destination_port||(!payload&&size)) return Status::InvalidArgument;
    MacAddress mac{};
    if(destination==0xFFFFFFFFU) {
        for(u32 i=0;i<6;++i) mac.bytes[i]=0xFF;
    } else {
        const Status resolved=resolve_ipv4_neighbor(destination,&mac);
        if(resolved!=Status::Success) return resolved;
    }
    return send_udp(destination,mac,source_port,destination_port,payload,size);
}


Status connect_tcp(u16 local_port,u32 remote_ipv4,u16 remote_port,TcpHandler handler,
                   TcpConnectHandler connected,void* context) {
    if(!active) return Status::NotInitialized;
    if(!local_port||!remote_ipv4||!remote_port||!handler) return Status::InvalidArgument;
    if(TcpConnection* existing=find_tcp_connection(remote_ipv4,local_port,remote_port)) {
        if(existing->state==TcpConnectionState::Established) return Status::Success;
        return existing->state==TcpConnectionState::SynSent?Status::Pending:Status::Unsupported;
    }
    MacAddress mac{};
    const Status resolved=resolve_ipv4_neighbor(remote_ipv4,&mac);
    if(resolved!=Status::Success) return resolved;
    TcpConnection* connection=nullptr;
    for(auto& item:tcp_connections) if(item.state==TcpConnectionState::Closed) { connection=&item;break; }
    if(!connection) return Status::DeviceError;
    *connection={};
    connection->state=TcpConnectionState::SynSent;
    connection->remote_ipv4=remote_ipv4;connection->remote_mac=mac;
    connection->local_port=local_port;connection->remote_port=remote_port;
    connection->local_sequence=static_cast<u32>(zenith_interrupt_timer_ticks()*1103515245ULL+
                                                  (static_cast<u64>(local_port)<<16)+remote_port);
    connection->last_acknowledgement=connection->local_sequence;
    connection->peer_mss=536;connection->peer_window=0;
    connection->timestamps_negotiated=true;
    connection->congestion_window=5840;connection->slow_start_threshold=65535;
    connection->retransmission_timeout=50;
    connection->handler=handler;connection->connect_handler=connected;connection->context=context;
    const u32 sequence=connection->local_sequence;
    if(transmit_tcp_connection(*connection,sequence,0,0x02,nullptr,0)!=Status::Success||
       !remember_tcp_transmission(*connection,sequence,1,0x02,nullptr,0)) {
        *connection={};return Status::DeviceError;
    }
    ++connection->local_sequence;
    return Status::Pending;
}
Status connect_tcp_ipv6(u16 local_port,const u8 remote_ipv6[16],u16 remote_port,
                        TcpIpv6Handler handler,TcpConnectIpv6Handler connected,void* context) {
    if(!active) return Status::NotInitialized;
    if(!ipv6_configured) return Status::Unsupported;
    if(!local_port||!remote_ipv6||zero_ipv6(remote_ipv6)||!remote_port||!handler)
        return Status::InvalidArgument;
    if(TcpConnection* existing=find_tcp_connection_ipv6(remote_ipv6,local_port,remote_port)) {
        if(existing->state==TcpConnectionState::Established) return Status::Success;
        return existing->state==TcpConnectionState::SynSent?Status::Pending:Status::Unsupported;
    }
    u8 next_hop[16]{};(void)lookup_ipv6_route(remote_ipv6,next_hop);
    const Status resolved=resolve_ipv6_neighbor(remote_ipv6);
    if(resolved!=Status::Success) return resolved;
    MacAddress mac{};
    if(!ipv6_neighbor_mac(next_hop,&mac)) return Status::Pending;
    TcpConnection* connection=nullptr;
    for(auto& item:tcp_connections) if(item.state==TcpConnectionState::Closed) { connection=&item;break; }
    if(!connection) return Status::DeviceError;
    *connection={};
    connection->state=TcpConnectionState::SynSent;connection->ipv6=true;
    const u8* source_ipv6=select_ipv6_source(remote_ipv6);
    for(u32 i=0;i<16;++i) { connection->remote_ipv6[i]=remote_ipv6[i];connection->local_ipv6[i]=source_ipv6[i]; }
    connection->remote_mac=mac;connection->local_port=local_port;connection->remote_port=remote_port;
    connection->local_sequence=static_cast<u32>(zenith_interrupt_timer_ticks()*1103515245ULL+
                                                  (static_cast<u64>(local_port)<<16)+remote_port);
    connection->last_acknowledgement=connection->local_sequence;
    connection->peer_mss=1220;connection->timestamps_negotiated=true;
    connection->congestion_window=5840;connection->slow_start_threshold=65535;
    connection->retransmission_timeout=50;
    connection->handler6=handler;connection->connect_handler6=connected;connection->context=context;
    const u32 sequence=connection->local_sequence;
    if(transmit_tcp_connection(*connection,sequence,0,0x02,nullptr,0)!=Status::Success||
       !remember_tcp_transmission(*connection,sequence,1,0x02,nullptr,0)) {
        *connection={};return Status::DeviceError;
    }
    ++connection->local_sequence;
    return Status::Pending;
}

Status listen_tcp(u16 port,TcpHandler handler,void* context) {
    return listen_tcp_with_accept(port,handler,nullptr,context);
}
Status listen_tcp_with_accept(u16 port,TcpHandler handler,TcpAcceptHandler accept_handler,void* context) {
    if(!active) return Status::NotInitialized;
    if(!port||!handler) return Status::InvalidArgument;
    for(const auto& item:tcp_listeners) if(item.handler&&item.port==port) return Status::InvalidArgument;
    for(auto& item:tcp_listeners) if(!item.handler) {
        item={port,handler,context,accept_handler,nullptr,nullptr};
        debug_marker("ZENITH_TCP_LISTENING\\n");
        return Status::Success;
    }
    return Status::DeviceError;
}
Status unlisten_tcp(u16 port,void* context) {
    if(!active||!port) return Status::InvalidArgument;
    for(auto& item:tcp_listeners)
        if(item.handler&&item.port==port&&item.context==context) { item={};return Status::Success; }
    return Status::Unsupported;
}
Status listen_tcp_ipv6(u16 port,TcpIpv6Handler handler,void* context) {
    return listen_tcp_ipv6_with_accept(port,handler,nullptr,context);
}
Status listen_tcp_ipv6_with_accept(u16 port,TcpIpv6Handler handler,
                                   TcpAcceptIpv6Handler accept_handler,void* context) {
    if(!active) return Status::NotInitialized;
    if(!ipv6_configured) return Status::Unsupported;
    if(!port||!handler) return Status::InvalidArgument;
    for(const auto& item:tcp6_listeners)
        if(item.handler&&item.port==port) return Status::InvalidArgument;
    for(auto& item:tcp6_listeners) if(!item.handler) {
        item={port,handler,context,accept_handler,nullptr,nullptr};
        return Status::Success;
    }
    return Status::DeviceError;
}
Status unlisten_tcp_ipv6(u16 port,void* context) {
    if(!active||!port) return Status::InvalidArgument;
    for(auto& item:tcp6_listeners)
        if(item.handler&&item.port==port&&item.context==context) { item={};return Status::Success; }
    return Status::Unsupported;
}

Status send_tcp_ipv6(u16 local_port,const u8 remote_ip[16],u16 remote_port,
                      const void* payload,u16 size) {
    if(!active) return Status::NotInitialized;
    if(!ipv6_configured) return Status::Unsupported;
    if(!local_port||!remote_ip||zero_ipv6(remote_ip)||!remote_port||
       (!payload&&size)||size>5840) return Status::InvalidArgument;
    TcpConnection* connection=find_tcp_connection_ipv6(remote_ip,local_port,remote_port);
    if(!connection) return Status::Unsupported;
    if(connection->state==TcpConnectionState::SynSent) return Status::Pending;
    if(connection->state!=TcpConnectionState::Established&&connection->state!=TcpConnectionState::CloseWait) return Status::Unsupported;
    if(!size) return transmit_tcp_ipv6(connection->local_ipv6,remote_ip,connection->remote_mac,local_port,remote_port,
                                       connection->local_sequence,connection->remote_sequence,
                                       0x10,nullptr,0);
    const u32 mss=connection->peer_mss?connection->peer_mss:1460U;
    const u32 segments=(static_cast<u32>(size)+mss-1U)/mss;
    u32 free_flights=0,outstanding_bytes=0;
    for(const auto& flight:connection->flights) {
        if(!flight.active) ++free_flights;
        else outstanding_bytes+=flight.sequence_length;
    }
    const u32 send_window=connection->peer_window<connection->congestion_window?
        connection->peer_window:connection->congestion_window;
    if(!connection->peer_window)
        return queue_tcp_pending(*connection,payload,size)?Status::Pending:Status::Unsupported;
    if(segments>free_flights||outstanding_bytes>=send_window||
       static_cast<u32>(size)>send_window-outstanding_bytes) return Status::Unsupported;
    const auto* bytes=static_cast<const u8*>(payload);
    u32 offset=0;
    while(offset<size) {
        const u16 chunk=static_cast<u16>((static_cast<u32>(size)-offset)>1460U?
                                         1460U:(static_cast<u32>(size)-offset));
        const u32 sequence=connection->local_sequence;
        const Status result=transmit_tcp_ipv6(connection->local_ipv6,remote_ip,connection->remote_mac,local_port,remote_port,
                                              sequence,connection->remote_sequence,0x18,
                                              bytes+offset,chunk);
        if(result!=Status::Success) return result;
        if(!remember_tcp_transmission(*connection,sequence,chunk,0x18,bytes+offset,chunk))
            return Status::DeviceError;
        connection->local_sequence+=chunk;
        offset+=chunk;
    }
    return Status::Success;
}
Status send_tcp(u16 local_port,u32 remote_ip,u16 remote_port,const void* payload,u16 size) {
    if(!active) return Status::NotInitialized;
    if(!local_port||!remote_ip||!remote_port||(!payload&&size)||size>5840)
        return Status::InvalidArgument;
    TcpConnection* connection=find_tcp_connection(remote_ip,local_port,remote_port);
    if(!connection) return Status::Unsupported;
    if(connection->state==TcpConnectionState::SynSent) return Status::Pending;
    if(connection->state!=TcpConnectionState::Established&&connection->state!=TcpConnectionState::CloseWait) return Status::Unsupported;
    if(!size) return transmit_tcp_connection_ack(*connection);
    const u32 mss=connection->peer_mss?connection->peer_mss:1460U;
    const u32 segments=(static_cast<u32>(size)+mss-1U)/mss;
    u32 free_flights=0,outstanding_bytes=0;
    for(const auto& flight:connection->flights) {
        if(!flight.active) ++free_flights;
        else outstanding_bytes+=flight.sequence_length;
    }
    const u32 send_window=connection->peer_window<connection->congestion_window?
        connection->peer_window:connection->congestion_window;
    if(!connection->peer_window)
        return queue_tcp_pending(*connection,payload,size)?Status::Pending:Status::Unsupported;
    if(segments>free_flights||outstanding_bytes>=send_window||
       static_cast<u32>(size)>send_window-outstanding_bytes)
        return Status::Unsupported;
    const auto* bytes=static_cast<const u8*>(payload);
    u32 offset=0;
    while(offset<size) {
        const u16 chunk=static_cast<u16>((static_cast<u32>(size)-offset)>mss?
                                         mss:(static_cast<u32>(size)-offset));
        const u32 sequence=connection->local_sequence;
        const Status result=transmit_tcp_connection(*connection,sequence,connection->remote_sequence,
                                                      0x18,bytes+offset,chunk);
        if(result!=Status::Success) return result;
        if(!remember_tcp_transmission(*connection,sequence,chunk,0x18,bytes+offset,chunk))
            return Status::DeviceError;
        connection->local_sequence+=chunk;
        offset+=chunk;
    }
    debug_marker("ZENITH_TCP_SEND_OK\\n");
    return Status::Success;
}

Status shutdown_tcp_connection(TcpConnection* connection) {
    if(!connection) return Status::InvalidArgument;
    if(connection->state==TcpConnectionState::FinWait1||connection->state==TcpConnectionState::FinWait2||
       connection->state==TcpConnectionState::Closing||connection->state==TcpConnectionState::LastAck||
       connection->state==TcpConnectionState::TimeWait) return Status::Success;
    if(connection->state==TcpConnectionState::SynSent||connection->state==TcpConnectionState::SynReceived) {
        (void)transmit_tcp_connection(*connection,connection->local_sequence,
                                      connection->remote_sequence,0x14,nullptr,0);
        *connection={};return Status::Success;
    }
    if(connection->state!=TcpConnectionState::Established&&connection->state!=TcpConnectionState::CloseWait)
        return Status::Unsupported;
    const u32 sequence=connection->local_sequence;
    if(transmit_tcp_connection(*connection,sequence,connection->remote_sequence,0x11,nullptr,0)!=Status::Success)
        return Status::DeviceError;
    if(!remember_tcp_transmission(*connection,sequence,1,0x11,nullptr,0)) return Status::DeviceError;
    ++connection->local_sequence;
    connection->state=connection->state==TcpConnectionState::CloseWait?
        TcpConnectionState::LastAck:TcpConnectionState::FinWait1;
    connection->state_since=zenith_interrupt_timer_ticks();
    return Status::Success;
}
Status close_tcp(u16 local_port,u32 remote_ipv4,u16 remote_port) {
    return shutdown_tcp_connection(find_tcp_connection(remote_ipv4,local_port,remote_port));
}
Status close_tcp_ipv6(u16 local_port,const u8 remote_ipv6[16],u16 remote_port) {
    if(!remote_ipv6) return Status::InvalidArgument;
    return shutdown_tcp_connection(find_tcp_connection_ipv6(remote_ipv6,local_port,remote_port));
}
u32 tcp_connection_count() {
    u32 count=0;
    for(const auto& item:tcp_connections) if(item.state==TcpConnectionState::Established) ++count;
    return count;
}
namespace {
SocketRecord* find_socket_locked(u64 owner,u32 handle) {
    for(auto& item:sockets)
        if(item.state!=SocketState::Free&&item.owner_process==owner&&item.handle==handle)
            return &item;
    return nullptr;
}
SocketRecord* allocate_socket_locked(u64 owner) {
    for(auto& item:sockets) if(item.state==SocketState::Free) {
        item={};
        item.owner_process=owner;
        item.handle=next_socket_handle++;
        if(!item.handle) item.handle=next_socket_handle++;
        return &item;
    }
    return nullptr;
}
void socket_udp4_handler(u32 source,u16 source_port,const u8* payload,u16 size,void* context) {
    auto* socket=static_cast<SocketRecord*>(context);
    if(!socket||!payload||size>1472) return;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    if(socket->state==SocketState::Free||socket->type!=SocketType::Datagram||
       socket->family!=SocketFamily::IPv4||socket->datagram_count==kSocketDatagrams) return;
    auto& packet=socket->datagrams[socket->datagram_tail];
    packet.size=size;packet.peer={};packet.peer.family=SocketFamily::IPv4;
    packet.peer.port=source_port;packet.peer.ipv4=source;
    for(u16 i=0;i<size;++i) packet.bytes[i]=payload[i];
    socket->datagram_tail=static_cast<u8>((socket->datagram_tail+1U)%kSocketDatagrams);
    ++socket->datagram_count;
}
void socket_udp6_handler(const u8 source[16],u16 source_port,const u8* payload,u16 size,void* context) {
    auto* socket=static_cast<SocketRecord*>(context);
    if(!socket||!source||!payload||size>1472) return;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    if(socket->state==SocketState::Free||socket->type!=SocketType::Datagram||
       socket->family!=SocketFamily::IPv6||socket->datagram_count==kSocketDatagrams) return;
    auto& packet=socket->datagrams[socket->datagram_tail];
    packet.size=size;packet.peer={};packet.peer.family=SocketFamily::IPv6;
    packet.peer.port=source_port;
    for(u32 i=0;i<16;++i) packet.peer.ipv6[i]=source[i];
    for(u16 i=0;i<size;++i) packet.bytes[i]=payload[i];
    socket->datagram_tail=static_cast<u8>((socket->datagram_tail+1U)%kSocketDatagrams);
    ++socket->datagram_count;
}
void socket_tcp_accept4(u16 local_port,u32 remote_ip,u16 remote_port,void* context) {
    auto* listener=static_cast<SocketRecord*>(context);
    if(!listener) return;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    if(listener->state!=SocketState::Listening||listener->accept_count==kSocketDatagrams) return;
    SocketRecord* child=allocate_socket_locked(listener->owner_process);
    if(!child) return;
    child->parent_handle=listener->handle;child->family=SocketFamily::IPv4;
    child->type=SocketType::Stream;child->state=SocketState::Connected;
    child->local_port=local_port;child->peer={};child->peer.family=SocketFamily::IPv4;
    child->peer.port=remote_port;child->peer.ipv4=remote_ip;child->peer_valid=true;
    if(auto* connection=find_tcp_connection(remote_ip,local_port,remote_port)) { connection->window_context=child;connection->last_advertised_window=current_tcp_receive_window(*connection); }
    const u8 tail=static_cast<u8>((listener->accept_head+listener->accept_count)%kSocketDatagrams);
    listener->accept_queue[tail]=child->handle;++listener->accept_count;
}
void socket_tcp_accept6(u16 local_port,const u8 remote_ip[16],u16 remote_port,void* context) {
    auto* listener=static_cast<SocketRecord*>(context);
    if(!listener||!remote_ip) return;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    if(listener->state!=SocketState::Listening||listener->accept_count==kSocketDatagrams) return;
    SocketRecord* child=allocate_socket_locked(listener->owner_process);
    if(!child) return;
    child->parent_handle=listener->handle;child->family=SocketFamily::IPv6;
    child->type=SocketType::Stream;child->state=SocketState::Connected;
    child->local_port=local_port;child->peer={};child->peer.family=SocketFamily::IPv6;
    child->peer.port=remote_port;
    for(u32 i=0;i<16;++i) child->peer.ipv6[i]=remote_ip[i];
    child->peer_valid=true;
    if(auto* connection=find_tcp_connection_ipv6(remote_ip,local_port,remote_port)) { connection->window_context=child;connection->last_advertised_window=current_tcp_receive_window(*connection); }
    const u8 tail=static_cast<u8>((listener->accept_head+listener->accept_count)%kSocketDatagrams);
    listener->accept_queue[tail]=child->handle;++listener->accept_count;
}
void socket_tcp4_data(u16 local_port,u32 remote_ip,u16 remote_port,
                      const u8* payload,u16 size,void* context) {
    auto* listener=static_cast<SocketRecord*>(context);
    if(!listener||!payload) return;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    for(auto& child:sockets) {
        if(child.state!=SocketState::Connected||child.parent_handle!=listener->handle||
           child.local_port!=local_port||child.peer.family!=SocketFamily::IPv4||
           child.peer.ipv4!=remote_ip||child.peer.port!=remote_port) continue;
        const u32 available=kSocketStreamBytes-child.stream_count; if(size>available) return;
        const u32 accepted=size;
        for(u32 i=0;i<accepted;++i) {
            child.stream_bytes[child.stream_tail]=payload[i];
            child.stream_tail=(child.stream_tail+1U)%kSocketStreamBytes;
        }
        child.stream_count+=accepted;
        return;
    }
}
void socket_tcp6_data(u16 local_port,const u8 remote_ip[16],u16 remote_port,
                      const u8* payload,u16 size,void* context) {
    auto* listener=static_cast<SocketRecord*>(context);
    if(!listener||!remote_ip||!payload) return;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    for(auto& child:sockets) {
        if(child.state!=SocketState::Connected||child.parent_handle!=listener->handle||
           child.local_port!=local_port||child.peer.family!=SocketFamily::IPv6||
           child.peer.port!=remote_port||!equal_ipv6(child.peer.ipv6,remote_ip)) continue;
        const u32 available=kSocketStreamBytes-child.stream_count; if(size>available) return;
        const u32 accepted=size;
        for(u32 i=0;i<accepted;++i) {
            child.stream_bytes[child.stream_tail]=payload[i];
            child.stream_tail=(child.stream_tail+1U)%kSocketStreamBytes;
        }
        child.stream_count+=accepted;
        return;
    }
}
void socket_tcp_client_connected4(u16,u32,u16,void* context) {
    auto* socket=static_cast<SocketRecord*>(context);
    if(!socket) return;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    if(socket->state==SocketState::Connecting) socket->state=SocketState::Connected;
}
u16 socket_tcp_receive_window(void* context) { auto* socket=static_cast<SocketRecord*>(context); if(!socket) return 0; zenith::kernel::synchronization::LockGuard guard(socket_lock); if(socket->state==SocketState::Free||socket->peer_closed) return 0; const u32 available=kSocketStreamBytes-socket->stream_count; return static_cast<u16>(available>kTcpReceiveWindow?kTcpReceiveWindow:available); }
void socket_tcp_peer_closed(void* context) { auto* socket=static_cast<SocketRecord*>(context); if(!socket) return; zenith::kernel::synchronization::LockGuard guard(socket_lock); if(socket->state!=SocketState::Free) socket->peer_closed=true; }
void socket_tcp_client_connected6(u16,const u8[16],u16,void* context) {
    socket_tcp_client_connected4(0,0,0,context);
}
void socket_tcp_client_data4(u16,u32 remote_ip,u16 remote_port,const u8* payload,u16 size,void* context) {
    auto* socket=static_cast<SocketRecord*>(context);
    if(!socket||!payload) return;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    if((socket->state!=SocketState::Connecting&&socket->state!=SocketState::Connected)||
       socket->peer.family!=SocketFamily::IPv4||socket->peer.ipv4!=remote_ip||
       socket->peer.port!=remote_port) return;
    const u32 available=kSocketStreamBytes-socket->stream_count; if(size>available) return;
    const u32 accepted=size;
    for(u32 i=0;i<accepted;++i) {
        socket->stream_bytes[socket->stream_tail]=payload[i];
        socket->stream_tail=(socket->stream_tail+1U)%kSocketStreamBytes;
    }
    socket->stream_count+=accepted;
}
void socket_tcp_client_data6(u16,const u8 remote_ip[16],u16 remote_port,
                              const u8* payload,u16 size,void* context) {
    auto* socket=static_cast<SocketRecord*>(context);
    if(!socket||!remote_ip||!payload) return;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    if((socket->state!=SocketState::Connecting&&socket->state!=SocketState::Connected)||
       socket->peer.family!=SocketFamily::IPv6||socket->peer.port!=remote_port||
       !equal_ipv6(socket->peer.ipv6,remote_ip)) return;
    const u32 available=kSocketStreamBytes-socket->stream_count; if(size>available) return;
    const u32 accepted=size;
    for(u32 i=0;i<accepted;++i) {
        socket->stream_bytes[socket->stream_tail]=payload[i];
        socket->stream_tail=(socket->stream_tail+1U)%kSocketStreamBytes;
    }
    socket->stream_count+=accepted;
}
}
Status socket_open(u64 process_id,SocketFamily family,SocketType type,u32* handle) {
    if(!active) return Status::NotInitialized;
    if(!process_id||!handle||(family!=SocketFamily::IPv4&&family!=SocketFamily::IPv6)||
       (type!=SocketType::Datagram&&type!=SocketType::Stream)) return Status::InvalidArgument;
    if(family==SocketFamily::IPv6&&!ipv6_configured) return Status::Unsupported;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    SocketRecord* socket=allocate_socket_locked(process_id);
    if(!socket) return Status::DeviceError;
    socket->family=family;socket->type=type;socket->state=SocketState::Created;
    *handle=socket->handle;
    return Status::Success;
}
Status socket_bind(u64 process_id,u32 handle,u16 port) {
    if(!port) return Status::InvalidArgument;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    SocketRecord* socket=find_socket_locked(process_id,handle);
    if(!socket||socket->state!=SocketState::Created) return Status::Unsupported;
    if(socket->type==SocketType::Datagram) {
        const Status result=socket->family==SocketFamily::IPv4?
            bind_udp(port,socket_udp4_handler,socket):
            bind_udp_ipv6(port,socket_udp6_handler,socket);
        if(result!=Status::Success) return result;
    }
    socket->local_port=port;socket->state=SocketState::Bound;
    return Status::Success;
}
Status socket_listen(u64 process_id,u32 handle) {
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    SocketRecord* socket=find_socket_locked(process_id,handle);
    if(!socket||socket->state!=SocketState::Bound||socket->type!=SocketType::Stream)
        return Status::Unsupported;
    const Status result=socket->family==SocketFamily::IPv4?
        listen_tcp_with_accept(socket->local_port,socket_tcp4_data,socket_tcp_accept4,socket):
        listen_tcp_ipv6_with_accept(socket->local_port,socket_tcp6_data,socket_tcp_accept6,socket);
    if(result==Status::Success) { socket->state=SocketState::Listening;
        if(socket->family==SocketFamily::IPv4) { for(auto& l:tcp_listeners) if(l.handler&&l.port==socket->local_port&&l.context==socket) { l.window_handler=socket_tcp_receive_window;l.close_handler=socket_tcp_peer_closed; } }
        else { for(auto& l:tcp6_listeners) if(l.handler&&l.port==socket->local_port&&l.context==socket) { l.window_handler=socket_tcp_receive_window;l.close_handler=socket_tcp_peer_closed; } }
    }
    return result;
}
Status socket_accept(u64 process_id,u32 handle,u32* accepted_handle) {
    if(!accepted_handle) return Status::InvalidArgument;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    SocketRecord* socket=find_socket_locked(process_id,handle);
    if(!socket||socket->state!=SocketState::Listening) return Status::Unsupported;
    if(!socket->accept_count) return Status::Pending;
    const u32 child=socket->accept_queue[socket->accept_head];
    socket->accept_head=static_cast<u8>((socket->accept_head+1U)%kSocketDatagrams);
    --socket->accept_count;
    if(!find_socket_locked(process_id,child)) return Status::Pending;
    *accepted_handle=child;
    return Status::Success;
}
Status socket_connect(u64 process_id,u32 handle,const SocketAddress* peer) {
    if(!peer||!peer->port) return Status::InvalidArgument;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    SocketRecord* socket=find_socket_locked(process_id,handle);
    if(!socket||peer->family!=socket->family||
       (socket->state!=SocketState::Bound&&socket->state!=SocketState::Connecting&&
        socket->state!=SocketState::Connected)) return Status::Unsupported;
    if(peer->family==SocketFamily::IPv4&&!peer->ipv4) return Status::InvalidArgument;
    if(peer->family==SocketFamily::IPv6&&zero_ipv6(peer->ipv6)) return Status::InvalidArgument;
    if(socket->peer_valid&&socket->state!=SocketState::Bound&&
       (socket->peer.port!=peer->port||
        (peer->family==SocketFamily::IPv4?socket->peer.ipv4!=peer->ipv4:
         !equal_ipv6(socket->peer.ipv6,peer->ipv6)))) return Status::InvalidArgument;
    socket->peer=*peer;socket->peer_valid=true;
    if(socket->type==SocketType::Datagram) {
        socket->state=SocketState::Connected;
        return Status::Success;
    }
    if(socket->state==SocketState::Connected) return Status::Success;
    socket->state=SocketState::Connecting;
    const Status result=peer->family==SocketFamily::IPv4?
        connect_tcp(socket->local_port,peer->ipv4,peer->port,socket_tcp_client_data4,
                    socket_tcp_client_connected4,socket):
        connect_tcp_ipv6(socket->local_port,peer->ipv6,peer->port,socket_tcp_client_data6,
                         socket_tcp_client_connected6,socket);
    if(result==Status::Success||result==Status::Pending) { TcpConnection* connection=peer->family==SocketFamily::IPv4?find_tcp_connection(peer->ipv4,socket->local_port,peer->port):find_tcp_connection_ipv6(peer->ipv6,socket->local_port,peer->port); if(connection) { connection->window_handler=socket_tcp_receive_window;connection->close_handler=socket_tcp_peer_closed;connection->window_context=socket;connection->last_advertised_window=static_cast<u16>(kTcpReceiveWindow); } if(result==Status::Success) socket->state=SocketState::Connected; }
    else socket->state=SocketState::Bound;
    return result;
}
Status socket_send(u64 process_id,u32 handle,const void* payload,u16 size) {
    if(!payload&&size) return Status::InvalidArgument;
    SocketFamily family{};SocketType type{};u16 local_port=0;SocketAddress peer{};
    SocketRecord* socket_context=nullptr;
    {
        zenith::kernel::synchronization::LockGuard guard(socket_lock);
        SocketRecord* socket=find_socket_locked(process_id,handle);
        if(!socket||!socket->peer_valid||socket->local_write_closed||
           (socket->state!=SocketState::Connected&&socket->state!=SocketState::Connecting))
            return Status::Unsupported;
        socket_context=socket;
        family=socket->family;type=socket->type;local_port=socket->local_port;peer=socket->peer;
    }
    if(type==SocketType::Datagram) {
        if(size>1472) return Status::InvalidArgument;
        if(family==SocketFamily::IPv4)
            return send_udp_auto(peer.ipv4,local_port,peer.port,payload,size);
        return send_udp_ipv6_auto(peer.ipv6,local_port,peer.port,payload,size);
    }
    if(family==SocketFamily::IPv4) {
        const Status connected=connect_tcp(local_port,peer.ipv4,peer.port,socket_tcp_client_data4,
                                             socket_tcp_client_connected4,socket_context);
        if(connected==Status::Pending) return Status::Pending;
        if(connected!=Status::Success) return connected;
        return send_tcp(local_port,peer.ipv4,peer.port,payload,size);
    }
    const Status connected=connect_tcp_ipv6(local_port,peer.ipv6,peer.port,socket_tcp_client_data6,
                                             socket_tcp_client_connected6,socket_context);
    if(connected==Status::Pending) return Status::Pending;
    if(connected!=Status::Success) return connected;
    return send_tcp_ipv6(local_port,peer.ipv6,peer.port,payload,size);
}
Status socket_shutdown_write(u64 process_id,u32 handle) {
    SocketFamily family{};SocketAddress peer{};u16 local_port=0;
    {
        zenith::kernel::synchronization::LockGuard guard(socket_lock);
        SocketRecord* socket=find_socket_locked(process_id,handle);
        if(!socket||socket->type!=SocketType::Stream||!socket->peer_valid||
           socket->state!=SocketState::Connected||socket->local_write_closed)
            return Status::Unsupported;
        socket->local_write_closed=true;family=socket->family;peer=socket->peer;local_port=socket->local_port;
    }
    const Status result=family==SocketFamily::IPv4?
        close_tcp(local_port,peer.ipv4,peer.port):close_tcp_ipv6(local_port,peer.ipv6,peer.port);
    if(result!=Status::Success) {
        zenith::kernel::synchronization::LockGuard guard(socket_lock);
        if(auto* socket=find_socket_locked(process_id,handle)) socket->local_write_closed=false;
    }
    return result;
}
Status socket_receive(u64 process_id,u32 handle,void* output,u16 capacity,u16* received,SocketAddress* peer) {
    if(!received||(!output&&capacity)) return Status::InvalidArgument;
    *received=0;
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    SocketRecord* socket=find_socket_locked(process_id,handle);
    if(!socket||(socket->state!=SocketState::Connected&&socket->state!=SocketState::Bound&&socket->state!=SocketState::Connecting))
        return Status::Unsupported;
    if(socket->type==SocketType::Datagram) {
        if(!socket->datagram_count) return Status::Pending;
        const auto& packet=socket->datagrams[socket->datagram_head];
        const u16 copied=packet.size<capacity?packet.size:capacity;
        auto* bytes=static_cast<u8*>(output);
        for(u16 i=0;i<copied;++i) bytes[i]=packet.bytes[i];
        if(peer) *peer=packet.peer;
        *received=copied;
        socket->datagrams[socket->datagram_head]={};
        socket->datagram_head=static_cast<u8>((socket->datagram_head+1U)%kSocketDatagrams);
        --socket->datagram_count;
        return Status::Success;
    }
    if(!socket->stream_count) return socket->peer_closed?Status::Success:Status::Pending;
    const u32 copied=socket->stream_count<capacity?socket->stream_count:capacity;
    auto* bytes=static_cast<u8*>(output);
    for(u32 i=0;i<copied;++i) {
        bytes[i]=socket->stream_bytes[socket->stream_head];
        socket->stream_head=(socket->stream_head+1U)%kSocketStreamBytes;
    }
    socket->stream_count-=copied;
    if(peer) *peer=socket->peer;
    *received=static_cast<u16>(copied);
    return Status::Success;
}
u32 close_process_sockets(u64 process_id) {
    if(!process_id) return 0;
    u32 handles[kMaximumSockets]{};u32 count=0;
    {
        zenith::kernel::synchronization::LockGuard guard(socket_lock);
        for(const auto& socket:sockets)
            if(socket.state!=SocketState::Free&&socket.owner_process==process_id&&count<kMaximumSockets)
                handles[count++]=socket.handle;
    }
    u32 closed=0;
    for(u32 i=0;i<count;++i)
        if(socket_close(process_id,handles[i])==Status::Success) ++closed;
    return closed;
}
Status socket_close(u64 process_id,u32 handle) {
    zenith::kernel::synchronization::LockGuard guard(socket_lock);
    SocketRecord* socket=find_socket_locked(process_id,handle);
    if(!socket) return Status::Unsupported;
    const SocketFamily family=socket->family;
    const SocketType type=socket->type;
    const SocketState state=socket->state;
    const u16 local_port=socket->local_port;
    const SocketAddress peer=socket->peer;
    if(state==SocketState::Listening) {
        if(family==SocketFamily::IPv4) (void)unlisten_tcp(local_port,socket);
        else (void)unlisten_tcp_ipv6(local_port,socket);
        for(auto& child:sockets) {
            if(child.state!=SocketState::Free&&child.parent_handle==handle) {
                TcpConnection* connection=child.family==SocketFamily::IPv4?
                    find_tcp_connection(child.peer.ipv4,child.local_port,child.peer.port):
                    find_tcp_connection_ipv6(child.peer.ipv6,child.local_port,child.peer.port);
                if(connection) {
                    connection->handler=nullptr;connection->handler6=nullptr;
                    connection->connect_handler=nullptr;connection->connect_handler6=nullptr;
                    connection->accept_handler=nullptr;connection->accept_handler6=nullptr;
                    connection->window_handler=nullptr;connection->close_handler=nullptr;
                    connection->window_context=nullptr;connection->context=nullptr;
                }
                if(!child.local_write_closed) {
                    if(child.family==SocketFamily::IPv4)
                        (void)close_tcp(child.local_port,child.peer.ipv4,child.peer.port);
                    else
                        (void)close_tcp_ipv6(child.local_port,child.peer.ipv6,child.peer.port);
                }
                child={};
            }
        }
    } else if(type==SocketType::Datagram&&state!=SocketState::Created) {
        if(family==SocketFamily::IPv4) (void)unbind_udp(local_port,socket);
        else (void)unbind_udp_ipv6(local_port,socket);
    } else if(type==SocketType::Stream&&(state==SocketState::Connected||state==SocketState::Connecting)) {
        TcpConnection* connection=family==SocketFamily::IPv4?
            find_tcp_connection(peer.ipv4,local_port,peer.port):
            find_tcp_connection_ipv6(peer.ipv6,local_port,peer.port);
        if(connection) {
            connection->handler=nullptr;connection->handler6=nullptr;
            connection->connect_handler=nullptr;connection->connect_handler6=nullptr;
            connection->accept_handler=nullptr;connection->accept_handler6=nullptr;
            connection->window_handler=nullptr;connection->close_handler=nullptr;
            connection->window_context=nullptr;connection->context=nullptr;
        }
        if(!socket->local_write_closed) {
            if(family==SocketFamily::IPv4) (void)close_tcp(local_port,peer.ipv4,peer.port);
            else (void)close_tcp_ipv6(local_port,peer.ipv6,peer.port);
        }
    }
    *socket={};
    return Status::Success;
}

Status dhcp_start() {
    if(!active) return Status::NotInitialized;
    if(dhcp_status==DhcpState::DiscoverSent||dhcp_status==DhcpState::RequestSent||dhcp_status==DhcpState::Bound)
        return Status::InvalidArgument;
    u8 packet[300]{};
    packet[0]=1; packet[1]=1; packet[2]=6; put32(packet+4,kDhcpXid); packet[10]=0x80;
    for(u32 i=0;i<6;++i) packet[28+i]=local_mac.bytes[i];
    packet[236]=0x63; packet[237]=0x82; packet[238]=0x53; packet[239]=0x63;
    u32 offset=240;
    packet[offset++]=53; packet[offset++]=1; packet[offset++]=1;
    packet[offset++]=55; packet[offset++]=4; packet[offset++]=1; packet[offset++]=3;
    packet[offset++]=6; packet[offset++]=15;
    packet[offset++]=61; packet[offset++]=7; packet[offset++]=1;
    for(u32 i=0;i<6;++i) packet[offset++]=local_mac.bytes[i];
    packet[offset++]=255;
    MacAddress broadcast{}; for(u32 i=0;i<6;++i) broadcast.bytes[i]=0xFF;
    const Status result=transmit_udp(0,0xFFFFFFFFU,broadcast,68,67,packet,static_cast<u16>(offset));
    if(result==Status::Success) dhcp_status=DhcpState::DiscoverSent;
    return result;
}
DhcpState dhcp_state() { return dhcp_status; }
Status poll(u32 budget, u32* processed) {
    if (!active) return Status::NotInitialized;
    if (!processed || !budget) return Status::InvalidArgument;
    *processed = 0;
    poll_slaac();
    poll_tcp_retransmissions();
    u8 frame[2048]{};
    while (*processed < budget) {
        u16 length = 0;
        const auto result = drivers::network::e1000::receive(frame, sizeof(frame), &length);
        if (result == drivers::network::e1000::Status::Busy) break;
        if (result != drivers::network::e1000::Status::Success) {
            ++counters.frames_dropped;
            if (result == drivers::network::e1000::Status::NotInitialized) return Status::DeviceError;
            continue;
        }
        ++*processed;
        ++counters.frames_received;
        (void)handle_frame(frame, length);
    }
    poll_slaac();
    poll_tcp_retransmissions();
    return *processed ? Status::Success : Status::NoFrame;
}
}
