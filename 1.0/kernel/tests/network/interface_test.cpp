#include <zenith/network/interface.hpp>
#include <zenith/network/packet.hpp>
#include <zenith/network/stack.hpp>
#include <zenith/drivers/network/e1000.hpp>
#include <cstdio>

namespace {
using namespace zenith;
u8 receive_frame[2048]{};
u16 receive_length = 0;
bool receive_pending = false;
u64 test_ticks = 0;
u8 transmitted_frame[2048]{};
u16 transmitted_length = 0;
const network::MacAddress device_mac{{0x02,0,0,0,0,1}};
const network::MacAddress peer_mac{{0x02,0,0,0,0,2}};
void put16(u8* p,u16 v){p[0]=static_cast<u8>(v>>8);p[1]=static_cast<u8>(v);}
void put32(u8* p,u32 v){p[0]=static_cast<u8>(v>>24);p[1]=static_cast<u8>(v>>16);p[2]=static_cast<u8>(v>>8);p[3]=static_cast<u8>(v);}
bool expect(bool value,const char* message){if(!value)std::fprintf(stderr,"FAIL: %s\n",message);return value;}
u8 tcp_received[4096]{};u32 tcp_received_size=0;
u32 tcp6_received_size=0;
void tcp_handler(u16,u32,u16,const u8* payload,u16 size,void*) { for(u16 i=0;i<size&&tcp_received_size<sizeof(tcp_received);++i)tcp_received[tcp_received_size++]=payload[i]; }
void tcp6_handler(u16,const u8 source[16],u16,const u8* payload,u16 size,void*) { if(source&&size==3&&payload[0]=='v'&&payload[1]=='6'&&payload[2]=='!')++tcp6_received_size; }
u32 udp6_received=0;
void udp6_handler(const u8 source[16],u16 port,const u8* payload,u16 size,void*) {
    if(source&&port==5353&&payload&&size==3&&payload[0]=='v'&&payload[1]=='6'&&payload[2]=='!') ++udp6_received;
}
u16 ipv6_checksum(const u8 source[16],const u8 destination[16],const u8* payload,u32 size,u8 protocol) {
    u8 pseudo[40+1500]{};
    for(u32 i=0;i<16;++i){pseudo[i]=source[i];pseudo[16+i]=destination[i];}
    pseudo[32]=static_cast<u8>(size>>24);pseudo[33]=static_cast<u8>(size>>16);
    pseudo[34]=static_cast<u8>(size>>8);pseudo[35]=static_cast<u8>(size);pseudo[39]=protocol;
    for(u32 i=0;i<size;++i)pseudo[40+i]=payload[i];
    return network::checksum(pseudo,40+size);
}
u16 build_ipv6_frame(u8* frame,const network::MacAddress& destination_mac,
                     const network::MacAddress& source_mac,const u8 source_ip[16],
                     const u8 destination_ip[16],u8 next_header,const u8* payload,u16 size) {
    for(u32 i=0;i<6;++i){frame[i]=destination_mac.bytes[i];frame[6+i]=source_mac.bytes[i];}
    put16(frame+12,0x86DD);
    u8* ip=frame+14;ip[0]=0x60;put16(ip+4,size);ip[6]=next_header;ip[7]=255;
    for(u32 i=0;i<16;++i){ip[8+i]=source_ip[i];ip[24+i]=destination_ip[i];}
    for(u32 i=0;i<size;++i)ip[40+i]=payload[i];
    return static_cast<u16>(14+40+size);
}
u16 read_be16(const u8* p){return static_cast<u16>((static_cast<u16>(p[0])<<8)|p[1]);}
u32 read_be32(const u8* p){return (static_cast<u32>(p[0])<<24)|(static_cast<u32>(p[1])<<16)|(static_cast<u32>(p[2])<<8)|p[3];}

u16 build_tcp6_frame(u8* frame,const network::MacAddress& destination_mac,
                     const network::MacAddress& source_mac,const u8 source_ip[16],
                     const u8 destination_ip[16],u16 source_port,u16 destination_port,
                     u32 sequence,u32 acknowledgement,u8 flags,const u8* payload,u16 payload_size) {
    for(u32 i=0;i<6;++i){frame[i]=destination_mac.bytes[i];frame[6+i]=source_mac.bytes[i];}
    put16(frame+12,0x86DD);
    u8* ip=frame+14;u8* tcp=ip+40;
    ip[0]=0x60;put16(ip+4,static_cast<u16>(20+payload_size));ip[6]=6;ip[7]=64;
    for(u32 i=0;i<16;++i){ip[8+i]=source_ip[i];ip[24+i]=destination_ip[i];}
    put16(tcp,source_port);put16(tcp+2,destination_port);put32(tcp+4,sequence);
    put32(tcp+8,acknowledgement);tcp[12]=0x50;tcp[13]=flags;put16(tcp+14,4096);
    for(u16 i=0;i<payload_size;++i)tcp[20+i]=payload[i];
    const u16 tcp_size=static_cast<u16>(20+payload_size);
    put16(tcp+16,ipv6_checksum(source_ip,destination_ip,tcp,tcp_size,6));
    return static_cast<u16>(14+40+tcp_size);
}
u16 build_tcp_frame(u8* frame,u32 source_ip,u32 destination_ip,u16 source_port,
                     u16 destination_port,u32 sequence,u32 acknowledgement,u8 flags,
                     u16 window=4096,const u8* options=nullptr,u8 options_size=0) {
    if(options_size>40||(options_size%4U)||(!options&&options_size)) return 0;
    const u16 header_size=static_cast<u16>(20U+options_size);
    const u16 tcp_size=header_size;
    for(u32 i=0;i<6;++i){frame[i]=device_mac.bytes[i];frame[6+i]=peer_mac.bytes[i];}
    put16(frame+12,0x0800);
    u8* ip=frame+14; u8* tcp=ip+20;
    ip[0]=0x45; put16(ip+2,static_cast<u16>(20+tcp_size)); put16(ip+4,19); put16(ip+6,0x4000);
    ip[8]=64; ip[9]=6; put32(ip+12,source_ip); put32(ip+16,destination_ip);
    put16(tcp,source_port);put16(tcp+2,destination_port);
    put32(tcp+4,sequence);put32(tcp+8,acknowledgement);
    tcp[12]=static_cast<u8>((header_size/4U)<<4);tcp[13]=flags;
    put16(tcp+14,window);put16(tcp+16,0);put16(tcp+18,0);
    for(u8 i=0;i<options_size;++i)tcp[20+i]=options[i];
    u8 pseudo[12+60]{};put32(pseudo,source_ip);put32(pseudo+4,destination_ip);
    pseudo[9]=6;put16(pseudo+10,tcp_size);
    for(u16 i=0;i<tcp_size;++i)pseudo[12+i]=tcp[i];
    put16(tcp+16,network::checksum(pseudo,12+tcp_size));
    put16(ip+10,network::checksum(ip,20));
    return static_cast<u16>(14+20+tcp_size);
}

u16 build_tcp_payload_frame(u8* frame,u32 source_ip,u32 destination_ip,u16 source_port,
                            u16 destination_port,u32 sequence,u32 acknowledgement,
                            u8 flags,const u8* payload,u16 payload_size) {
    for(u32 i=0;i<6;++i){frame[i]=device_mac.bytes[i];frame[6+i]=peer_mac.bytes[i];}
    put16(frame+12,0x0800);
    u8* ip=frame+14;u8* tcp=ip+20;
    ip[0]=0x45;put16(ip+2,static_cast<u16>(40+payload_size));put16(ip+4,20);put16(ip+6,0x4000);
    ip[8]=64;ip[9]=6;put32(ip+12,source_ip);put32(ip+16,destination_ip);
    put16(tcp,source_port);put16(tcp+2,destination_port);put32(tcp+4,sequence);
    put32(tcp+8,acknowledgement);tcp[12]=0x50;tcp[13]=flags;put16(tcp+14,4096);
    for(u16 i=0;i<payload_size;++i)tcp[20+i]=payload[i];
    const u16 tcp_size=static_cast<u16>(20+payload_size);
    u8 pseudo[12+20+1460]{};put32(pseudo,source_ip);put32(pseudo+4,destination_ip);
    pseudo[9]=6;put16(pseudo+10,tcp_size);
    for(u16 i=0;i<tcp_size;++i)pseudo[12+i]=tcp[i];
    put16(tcp+16,network::checksum(pseudo,12+tcp_size));put16(ip+10,network::checksum(ip,20));
    return static_cast<u16>(14+20+tcp_size);
}
void queue_frame(const u8* bytes,u16 length){for(u16 i=0;i<length;++i)receive_frame[i]=bytes[i];receive_length=length;receive_pending=true;}
}
extern "C" zenith::u64 zenith_interrupt_timer_ticks() { return test_ticks; }
namespace zenith::drivers::network::e1000 {
bool ready(){return true;}
bool mac_address(u8 output[6]){if(!output)return false;for(u32 i=0;i<6;++i)output[i]=device_mac.bytes[i];return true;}
Status send(const void* frame,u16 length){if(!frame||length>sizeof(transmitted_frame))return Status::InvalidArgument;const auto*p=static_cast<const u8*>(frame);for(u16 i=0;i<length;++i)transmitted_frame[i]=p[i];transmitted_length=length;return Status::Success;}
Status receive(void* frame,u16 capacity,u16* length){if(!frame||!length)return Status::InvalidArgument;*length=0;if(!receive_pending)return Status::Busy;if(receive_length>capacity)return Status::BufferTooSmall;auto*out=static_cast<u8*>(frame);for(u16 i=0;i<receive_length;++i)out[i]=receive_frame[i];*length=receive_length;receive_pending=false;return Status::Success;}
}
int main(){
 using namespace zenith;
 constexpr u32 local_ip=0x0A00020F,peer_ip=0x0A000202;
 bool ok=true;
 network::EthernetFrame ethernet{};u32 processed=0;
 ok&=expect(network::interface::initialize(local_ip),"network interface initialization");
 u8 local6[16]={0xFD,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1};
 u8 peer6[16]={0xFD,0,0,0,0,0,0,0,0,0,0,0,0,0,0,2};
 ok&=expect(network::interface::configure_ipv6(local6)==network::interface::Status::Success&&network::interface::ipv6_ready(),"configure IPv6 address");
 ok&=expect(network::interface::bind_udp_ipv6(5353,udp6_handler,nullptr)==network::interface::Status::Success,"bind UDP IPv6 port");
 const u8 udp6_payload[3]={'v','6','!'};
 ok&=expect(network::interface::send_udp_ipv6(peer6,peer_mac,5353,5353,udp6_payload,3)==network::interface::Status::Success,"send UDP IPv6 datagram");
 network::Ipv6Packet out6{};network::UdpDatagram out_udp6{};
 ok&=expect(network::parse_ethernet(transmitted_frame,transmitted_length,&ethernet)==network::Status::Success&&ethernet.ether_type==0x86DD&&network::parse_ipv6(ethernet.payload,ethernet.payload_size,&out6)==network::Status::Success&&network::parse_udp(out6.payload,out6.payload_size,&out_udp6)==network::Status::Success&&network::verify_udp_ipv6_checksum(out6.source,out6.destination,out6.payload,out6.payload_size),"outgoing UDP IPv6 frame and checksum");
 u8 udp_frame[14+40+11]{};u8 udp6_packet[11]={0x14,0xE9,0x14,0xE9,0,11,0,0,'v','6','!'};
 put16(udp6_packet+6,ipv6_checksum(peer6,local6,udp6_packet,sizeof(udp6_packet),17));
 const u16 udp_frame_size=build_ipv6_frame(udp_frame,device_mac,peer_mac,peer6,local6,17,udp6_packet,sizeof(udp6_packet));
 queue_frame(udp_frame,udp_frame_size);processed=0;
 ok&=expect(network::interface::poll(4,&processed)==network::interface::Status::Success&&udp6_received==1,"receive UDP IPv6 datagram");
 ok&=expect(network::interface::resolve_ipv6_neighbor(peer6)==network::interface::Status::Pending,"unresolved IPv6 neighbor triggers Neighbor Solicitation");
 u8 na[32]{};na[0]=136;na[4]=0x60;for(u32 i=0;i<16;++i)na[8+i]=peer6[i];na[24]=2;na[25]=1;for(u32 i=0;i<6;++i)na[26+i]=peer_mac.bytes[i];
 put16(na+2,ipv6_checksum(peer6,local6,na,sizeof(na),58));
 u8 na_frame[14+40+32]{};const u16 na_size=build_ipv6_frame(na_frame,device_mac,peer_mac,peer6,local6,58,na,sizeof(na));
 queue_frame(na_frame,na_size);processed=0;(void)network::interface::poll(4,&processed);
 network::MacAddress resolved{};ok&=expect(network::interface::ipv6_neighbor_mac(peer6,&resolved)&&resolved.bytes[5]==peer_mac.bytes[5],"Neighbor Advertisement populates IPv6 neighbor cache");
 ok&=expect(network::interface::send_udp_ipv6_auto(peer6,5353,5353,udp6_payload,3)==network::interface::Status::Success,"automatic UDPv6 send uses learned neighbor MAC");
 ok&=expect(network::parse_ethernet(transmitted_frame,transmitted_length,&ethernet)==network::Status::Success&&ethernet.ether_type==0x86DD&&network::parse_ipv6(ethernet.payload,ethernet.payload_size,&out6)==network::Status::Success&&network::verify_udp_ipv6_checksum(out6.source,out6.destination,out6.payload,out6.payload_size),"automatic UDPv6 transmit checksum");
 u8 echo6[11]={128,0,0,0,0x12,0x34,0,1,'p','i','6'};
 put16(echo6+2,ipv6_checksum(peer6,local6,echo6,sizeof(echo6),58));
 u8 echo_frame[14+40+11]{};const u16 echo_size=build_ipv6_frame(echo_frame,device_mac,peer_mac,peer6,local6,58,echo6,sizeof(echo6));
 queue_frame(echo_frame,echo_size);processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(network::parse_ethernet(transmitted_frame,transmitted_length,&ethernet)==network::Status::Success&&network::parse_ipv6(ethernet.payload,ethernet.payload_size,&out6)==network::Status::Success&&out6.next_header==58&&out6.payload[0]==129&&network::verify_icmpv6_checksum(out6.source,out6.destination,out6.payload,out6.payload_size),"ICMPv6 echo reply");
 u8 ns[24]{};ns[0]=135;for(u32 i=0;i<16;++i)ns[8+i]=local6[i];
 u8 solicited[16]={0xFF,0x02,0,0,0,0,0,0,0,0,0,1,0xFF,local6[13],local6[14],local6[15]};
 put16(ns+2,ipv6_checksum(peer6,solicited,ns,sizeof(ns),58));
 network::MacAddress solicited_mac{{0x33,0x33,0xFF,local6[13],local6[14],local6[15]}};
 u8 ns_frame[14+40+24]{};const u16 ns_size=build_ipv6_frame(ns_frame,solicited_mac,peer_mac,peer6,solicited,58,ns,sizeof(ns));
 queue_frame(ns_frame,ns_size);processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(network::parse_ethernet(transmitted_frame,transmitted_length,&ethernet)==network::Status::Success&&network::parse_ipv6(ethernet.payload,ethernet.payload_size,&out6)==network::Status::Success&&out6.payload[0]==136&&network::verify_icmpv6_checksum(out6.source,out6.destination,out6.payload,out6.payload_size),"Neighbor Solicitation receives valid Neighbor Advertisement");
 u8 arp[42]{};for(u32 i=0;i<6;++i){arp[i]=0xFF;arp[6+i]=peer_mac.bytes[i];}put16(arp+12,0x0806);
 network::MacAddress zero{};
 ok&=expect(network::build_arp_ipv4(arp+14,28,1,peer_mac,peer_ip,zero,local_ip)==network::StackStatus::Success,"build ARP request");
 queue_frame(arp,sizeof(arp));
 ok&=expect(network::interface::poll(4,&processed)==network::interface::Status::Success&&processed==1,"process ARP request");
 network::ArpIpv4Packet reply{};
 ok&=expect(transmitted_length==42&&network::parse_ethernet(transmitted_frame,transmitted_length,&ethernet)==network::Status::Success&&ethernet.ether_type==0x0806,"ARP reply Ethernet frame");
 ok&=expect(network::parse_arp_ipv4(ethernet.payload,ethernet.payload_size,&reply)==network::StackStatus::Success&&reply.operation==2&&reply.sender_ipv4==local_ip&&reply.target_ipv4==peer_ip,"ARP reply fields");

 u8 ping[14+20+11]{};for(u32 i=0;i<6;++i){ping[i]=device_mac.bytes[i];ping[6+i]=peer_mac.bytes[i];}put16(ping+12,0x0800);
 u8* ip=ping+14;ip[0]=0x45;put16(ip+2,31);put16(ip+4,7);put16(ip+6,0x4000);ip[8]=64;ip[9]=1;put32(ip+12,peer_ip);put32(ip+16,local_ip);
 u8* icmp=ip+20;icmp[0]=8;icmp[1]=0;put16(icmp+4,0x1234);put16(icmp+6,1);icmp[8]='p';icmp[9]='i';icmp[10]='n';put16(icmp+2,network::checksum(icmp,11));put16(ip+10,network::checksum(ip,20));
 queue_frame(ping,sizeof(ping));processed=0;
 ok&=expect(network::interface::poll(4,&processed)==network::interface::Status::Success&&processed==1,"process ICMP echo request");
 ok&=expect(network::parse_ethernet(transmitted_frame,transmitted_length,&ethernet)==network::Status::Success&&ethernet.ether_type==0x0800,"ICMP reply Ethernet frame");
 network::Ipv4Packet response{};network::Icmpv4Message echo{};
 ok&=expect(network::parse_ipv4(ethernet.payload,ethernet.payload_size,true,&response)==network::Status::Success&&response.source==local_ip&&response.destination==peer_ip,"ICMP reply IPv4 addresses/checksum");
 ok&=expect(network::parse_icmpv4(response.payload,response.payload_size,&echo)==network::StackStatus::Success&&echo.type==0&&echo.identifier==0x1234&&echo.sequence==1,"ICMP echo reply payload");
 const auto stats=network::interface::statistics();
 ok&=expect(stats.arp_replies==1&&stats.icmp_replies==1&&stats.frames_received==6&&stats.frames_sent==7,"network interface statistics");

 std::fprintf(stderr,"TCP_STAGE_LISTENER\\n");
 ok&=expect(network::interface::listen_tcp(4242,tcp_handler,nullptr)==network::interface::Status::Success,
            "register TCP listener");
 u8 syn[54]{};build_tcp_frame(syn,peer_ip,local_ip,50000,4242,0x1000,0,0x02);
 std::fprintf(stderr,"TCP_STAGE_SYN\\n");
 queue_frame(syn,sizeof(syn));processed=0;
 ok&=expect(network::interface::poll(4,&processed)==network::interface::Status::Success&&processed==1,
            "process TCP SYN");
 ok&=expect(transmitted_length==66&&transmitted_frame[47]==0x12,"transmit TCP SYN ACK");
 std::fprintf(stderr,"TCP_STAGE_SYNACK\\n");
 const u32 first_synack_sequence=read_be32(transmitted_frame+38);
 test_ticks=50;processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(network::interface::statistics().tcp_retransmissions==1,
            "retransmit unacknowledged SYN ACK");
 const u64 retry_ticks[5]={150,350,750,1150,1550};
 for(u32 retry=0;retry<4;++retry) {
     test_ticks=retry_ticks[retry];processed=0;(void)network::interface::poll(4,&processed);
 }
 test_ticks=1150;processed=0;(void)network::interface::poll(4,&processed);
 test_ticks=1550;processed=0;(void)network::interface::poll(4,&processed);
 std::fprintf(stderr,"TCP_STAGE_TIMEOUT\\n");
 ok&=expect(network::interface::statistics().tcp_retransmissions==5&&
            network::interface::statistics().tcp_timeouts==1,
            "bound TCP retries and expire stalled handshake");
 std::fprintf(stderr,"TCP_STAGE_SECOND_SYN\\n");
 const u8 syn_options[24]={2,4,0x05,0xB4,1,3,3,2,4,2,1,1,8,10,
                              0x11,0x11,0x11,0x11,0,0,0,0,1,1};
 u8 syn2[78]{};const u16 syn2_size=build_tcp_frame(syn2,peer_ip,local_ip,50001,4242,
                                                  0x2000,0,0x02,4096,syn_options,sizeof(syn_options));
 queue_frame(syn2,syn2_size);processed=0;(void)network::interface::poll(4,&processed);
 const u32 second_synack_sequence=read_be32(transmitted_frame+38);
 network::Ipv4Packet synack_ip{};network::TcpSegment synack_segment{};network::TcpOptions synack_options{};
 ok&=expect(network::parse_ipv4(transmitted_frame+14,transmitted_length-14,true,&synack_ip)==network::Status::Success&&
            network::parse_tcp(synack_ip.payload,synack_ip.payload_size,&synack_segment)==network::StackStatus::Success&&
            network::parse_tcp_options(synack_segment.options,synack_segment.options_size,&synack_options)==network::StackStatus::Success&&
            synack_options.has_mss&&synack_options.maximum_segment_size==1460&&
            synack_options.has_window_scale&&synack_options.window_scale==0&&
            synack_options.sack_permitted&&synack_options.has_timestamps&&
            synack_options.timestamp_echo==0x11111111,
            "TCP SYN-ACK negotiates MSS, window scaling, SACK and timestamps");
 u8 ack[54]{};build_tcp_frame(ack,peer_ip,local_ip,50001,4242,0x2001,
                               second_synack_sequence+1,0x10);
 queue_frame(ack,sizeof(ack));processed=0;(void)network::interface::poll(4,&processed);
 std::fprintf(stderr,"TCP_STAGE_HANDSHAKE\\n");
 ok&=expect(network::interface::tcp_connection_count()==1,"complete TCP three-way handshake");
 const u8 later_data[3]={'x','y','z'},first_data[3]={'a','b','c'};
 u8 later_frame[57]{};u16 later_size=build_tcp_payload_frame(later_frame,peer_ip,local_ip,50001,4242,0x2004,
     second_synack_sequence+1,0x18,later_data,3);
 queue_frame(later_frame,later_size);processed=0;(void)network::interface::poll(4,&processed);
 network::Ipv4Packet sack_ack_ip{};network::TcpSegment sack_ack_segment{};network::TcpOptions sack_ack_options{};
 ok&=expect(network::parse_ipv4(transmitted_frame+14,transmitted_length-14,true,&sack_ack_ip)==network::Status::Success&&
            network::parse_tcp(sack_ack_ip.payload,sack_ack_ip.payload_size,&sack_ack_segment)==network::StackStatus::Success&&
            network::parse_tcp_options(sack_ack_segment.options,sack_ack_segment.options_size,&sack_ack_options)==network::StackStatus::Success&&
            sack_ack_options.sack_block_count==1&&sack_ack_options.sack_left[0]==0x2004&&
            sack_ack_options.sack_right[0]==0x2007,
            "TCP ACK reports out-of-order payload using negotiated SACK");
 ok&=expect(tcp_received_size==0,"TCP buffers out-of-order payload without delivering it");
 u8 first_frame[57]{};u16 first_size=build_tcp_payload_frame(first_frame,peer_ip,local_ip,50001,4242,0x2001,
     second_synack_sequence+1,0x18,first_data,3);
 queue_frame(first_frame,first_size);processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(tcp_received_size==6&&tcp_received[0]=='a'&&tcp_received[2]=='c'&&tcp_received[3]=='x'&&tcp_received[5]=='z',
     "TCP reorders buffered segments before invoking the receive handler");
 std::fprintf(stderr,"TCP_STAGE_SEND\\n");
 const u8 payload[3]={'a','b','c'};
 ok&=expect(network::interface::send_tcp(4242,peer_ip,50001,payload,3)==
            network::interface::Status::Success,"send TCP payload");
 const u32 data_sequence=read_be32(transmitted_frame+38);
 test_ticks=1600;processed=0;(void)network::interface::poll(4,&processed);
 std::fprintf(stderr,"TCP_STAGE_RETX\\n");
 ok&=expect(network::interface::statistics().tcp_retransmissions==6&&
            read_be32(transmitted_frame+38)==data_sequence,
            "retransmit unacknowledged TCP data with stable sequence");
 u8 data_ack[54]{};build_tcp_frame(data_ack,peer_ip,local_ip,50001,4242,0x2001,
                                    data_sequence+3,0x10);
 queue_frame(data_ack,sizeof(data_ack));processed=0;(void)network::interface::poll(4,&processed);
 test_ticks=1600;processed=0;(void)network::interface::poll(4,&processed);
 std::fprintf(stderr,"TCP_STAGE_ACKED\\n");
 ok&=expect(network::interface::statistics().tcp_retransmissions==6,
            "stop TCP retransmission after acknowledgement");
 u8 large_payload[3000]{};for(u32 i=0;i<sizeof(large_payload);++i)large_payload[i]=static_cast<u8>(i);
 const u64 sent_before=network::interface::statistics().tcp_segments_sent;
 const u32 large_sequence=data_sequence+3;
 ok&=expect(network::interface::send_tcp(4242,peer_ip,50001,large_payload,1460)==
            network::interface::Status::Success,"send first TCP MSS window");
 ok&=expect(read_be32(transmitted_frame+38)==large_sequence,"first TCP window sequence");
 u8 partial_sack[12]={5,10,0,0,0,0,0,0,0,0,1,1};
 put32(partial_sack+2,large_sequence+100);put32(partial_sack+6,large_sequence+200);
 for(u32 duplicate=0;duplicate<3;++duplicate) {
     u8 duplicate_ack[66]{};
     const u16 duplicate_size=build_tcp_frame(duplicate_ack,peer_ip,local_ip,50001,4242,
         0x2007,large_sequence,0x10,4096,partial_sack,sizeof(partial_sack));
     queue_frame(duplicate_ack,duplicate_size);processed=0;(void)network::interface::poll(4,&processed);
 }
 ok&=expect(read_be32(transmitted_frame+38)==large_sequence&&
            read_be16(transmitted_frame+16)==140,
            "TCP fast retransmit sends only the unsacked prefix of a partially SACKed segment");
 u8 large_ack[54]{};build_tcp_frame(large_ack,peer_ip,local_ip,50001,4242,0x2007,
                                     large_sequence+1460,0x10);
 queue_frame(large_ack,sizeof(large_ack));processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(network::interface::send_tcp(4242,peer_ip,50001,large_payload+1460,1460)==
            network::interface::Status::Success,"send second TCP MSS window after cumulative ACK");
 ok&=expect(read_be32(transmitted_frame+38)==large_sequence+1460,"second TCP window sequence");
 build_tcp_frame(large_ack,peer_ip,local_ip,50001,4242,0x2007,large_sequence+2920,0x10);
 queue_frame(large_ack,sizeof(large_ack));processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(network::interface::send_tcp(4242,peer_ip,50001,large_payload+2920,80)==
            network::interface::Status::Success,"send final partial TCP segment");
 ok&=expect(network::interface::statistics().tcp_segments_sent==sent_before+3&&
            read_be32(transmitted_frame+38)==large_sequence+2920,"TCP congestion window grows across three sequenced segments");
 build_tcp_frame(large_ack,peer_ip,local_ip,50001,4242,0x2007,large_sequence+3000,0x10);
 queue_frame(large_ack,sizeof(large_ack));processed=0;(void)network::interface::poll(4,&processed);
 test_ticks=1601;processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(network::interface::statistics().tcp_retransmissions==6,
            "cumulative ACK retires every outstanding TCP segment");
 const u32 persist_sequence=large_sequence+3000;
 u8 zero_window_ack[54]{};
 const u16 zero_ack_size=build_tcp_frame(zero_window_ack,peer_ip,local_ip,50001,4242,
                                         0x2001,persist_sequence,0x10,0);
 queue_frame(zero_window_ack,zero_ack_size);processed=0;(void)network::interface::poll(4,&processed);
 const u8 queued_payload[5]={'p','e','r','s','t'};
 ok&=expect(network::interface::send_tcp(4242,peer_ip,50001,queued_payload,sizeof(queued_payload))==
            network::interface::Status::Pending,"TCP queues payload while peer advertises zero window");
 test_ticks+=100;processed=0;(void)network::interface::poll(4,&processed);
 network::Ipv4Packet probe_ip{};network::TcpSegment probe_segment{};
 ok&=expect(network::parse_ipv4(transmitted_frame+14,transmitted_length-14,true,&probe_ip)==network::Status::Success&&
            network::parse_tcp(probe_ip.payload,probe_ip.payload_size,&probe_segment)==network::StackStatus::Success&&
            probe_segment.sequence==persist_sequence&&probe_segment.payload_size==1&&probe_segment.payload[0]=='p',
            "TCP persist timer probes a zero-window peer with queued data");
 u8 probe_ack[54]{};
 const u16 probe_ack_size=build_tcp_frame(probe_ack,peer_ip,local_ip,50001,4242,
     0x2001,persist_sequence+1,0x10,4096);
 queue_frame(probe_ack,probe_ack_size);processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(read_be32(transmitted_frame+38)==persist_sequence+1,
            "TCP resumes queued data after peer window reopens");
 ok&=expect(network::interface::listen_tcp_ipv6(4243,tcp6_handler,nullptr)==network::interface::Status::Success,
            "register TCPv6 listener");
 u8 syn6[74]{};u16 syn6_size=build_tcp6_frame(syn6,device_mac,peer_mac,peer6,local6,50002,4243,
                                              0x3000,0,0x02,nullptr,0);
 queue_frame(syn6,syn6_size);processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(network::parse_ethernet(transmitted_frame,transmitted_length,&ethernet)==network::Status::Success&&
            network::parse_ipv6(ethernet.payload,ethernet.payload_size,&out6)==network::Status::Success&&
            out6.next_header==6&&network::verify_tcp_ipv6_checksum(out6.source,out6.destination,
            out6.payload,out6.payload_size),"TCPv6 SYN-ACK and checksum");
 network::TcpSegment tcp6_synack{};ok&=expect(network::parse_tcp(out6.payload,out6.payload_size,&tcp6_synack)==network::StackStatus::Success,
            "parse TCPv6 SYN-ACK");
 u8 ack6[74]{};u16 ack6_size=build_tcp6_frame(ack6,device_mac,peer_mac,peer6,local6,50002,4243,
                                              0x3001,tcp6_synack.sequence+1,0x10,nullptr,0);
 queue_frame(ack6,ack6_size);processed=0;(void)network::interface::poll(4,&processed);
 const u8 tcp6_payload[3]={'v','6','!'};
 u8 data6[77]{};u16 data6_size=build_tcp6_frame(data6,device_mac,peer_mac,peer6,local6,50002,4243,
                                                0x3001,tcp6_synack.sequence+1,0x18,tcp6_payload,3);
 queue_frame(data6,data6_size);processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(tcp6_received_size==1&&network::interface::tcp_connection_count()==2,
            "TCPv6 handshake and payload delivery");
 ok&=expect(network::interface::send_tcp_ipv6(4243,peer6,50002,tcp6_payload,3)==network::interface::Status::Success,
            "send TCPv6 payload");
 ok&=expect(network::parse_ethernet(transmitted_frame,transmitted_length,&ethernet)==network::Status::Success&&
            network::parse_ipv6(ethernet.payload,ethernet.payload_size,&out6)==network::Status::Success&&
            out6.next_header==6&&network::verify_tcp_ipv6_checksum(out6.source,out6.destination,
            out6.payload,out6.payload_size),"outgoing TCPv6 checksum");
 u8 tcp6_data_ack[74]{};
 const u16 tcp6_data_ack_size=build_tcp6_frame(tcp6_data_ack,device_mac,peer_mac,peer6,local6,
     50002,4243,0x3004,tcp6_synack.sequence+4,0x10,nullptr,0);
 queue_frame(tcp6_data_ack,tcp6_data_ack_size);processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(first_synack_sequence!=second_synack_sequence,"TCP connection sequence numbers vary");

 test_ticks=3000;
 ok&=expect(network::interface::resolve_ipv6_neighbor(peer6)==network::interface::Status::Pending,
            "IPv6 reachable neighbor ages into NUD probe state");
 ok&=expect(network::parse_ethernet(transmitted_frame,transmitted_length,&ethernet)==network::Status::Success&&
            network::parse_ipv6(ethernet.payload,ethernet.payload_size,&out6)==network::Status::Success&&
            out6.next_header==58&&out6.payload[0]==135,
            "NUD sends a Neighbor Solicitation when reachability expires");
 test_ticks+=100;
 ok&=expect(network::interface::resolve_ipv6_neighbor(peer6)==network::interface::Status::Pending,
            "IPv6 NUD retransmits a probe after its retry interval");
 na[2]=na[3]=0;
 put16(na+2,ipv6_checksum(peer6,local6,na,sizeof(na),58));
 queue_frame(na_frame,na_size);processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(network::interface::resolve_ipv6_neighbor(peer6)==network::interface::Status::Success,
            "solicited Neighbor Advertisement restores reachable state");
 u32 udp_socket=0;
 ok&=expect(network::interface::socket_open(99,network::interface::SocketFamily::IPv4,
      network::interface::SocketType::Datagram,&udp_socket)==network::interface::Status::Success,
      "process-owned UDP socket allocation");
 ok&=expect(network::interface::socket_bind(99,udp_socket,5555)==network::interface::Status::Success,
      "UDP socket bind");
 network::interface::SocketAddress udp_peer{};udp_peer.family=network::interface::SocketFamily::IPv4;
 udp_peer.port=9000;udp_peer.ipv4=peer_ip;
 ok&=expect(network::interface::socket_connect(99,udp_socket,&udp_peer)==network::interface::Status::Success,
      "UDP socket peer assignment");
 const u8 udp_request[3]={'r','e','q'};
 ok&=expect(network::interface::socket_send(99,udp_socket,udp_request,sizeof(udp_request))==
      network::interface::Status::Pending&&transmitted_length==42&&read_be16(transmitted_frame+12)==0x0806,
      "UDP socket resolves IPv4 peer with ARP before sending");
 u8 arp_reply[42]{};
 for(u32 i=0;i<6;++i){arp_reply[i]=device_mac.bytes[i];arp_reply[6+i]=peer_mac.bytes[i];}
 put16(arp_reply+12,0x0806);
 ok&=expect(network::build_arp_ipv4(arp_reply+14,28,2,peer_mac,peer_ip,device_mac,local_ip)==
      network::StackStatus::Success,"build ARP neighbor response");
 queue_frame(arp_reply,sizeof(arp_reply));processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(network::interface::socket_send(99,udp_socket,udp_request,sizeof(udp_request))==
      network::interface::Status::Success&&read_be16(transmitted_frame+12)==0x0800&&
      transmitted_frame[14+9]==17,"UDP socket sends after ARP neighbor resolution");
 u8 udp_response[45]{};
 for(u32 i=0;i<6;++i){udp_response[i]=device_mac.bytes[i];udp_response[6+i]=peer_mac.bytes[i];}
 put16(udp_response+12,0x0800);
 u8* udp_ip=udp_response+14;udp_ip[0]=0x45;put16(udp_ip+2,31);put16(udp_ip+4,91);
 put16(udp_ip+6,0x4000);udp_ip[8]=64;udp_ip[9]=17;put32(udp_ip+12,peer_ip);put32(udp_ip+16,local_ip);
 put16(udp_ip+10,network::checksum(udp_ip,20));
 u8* udp_header=udp_ip+20;put16(udp_header,9000);put16(udp_header+2,5555);
 put16(udp_header+4,11);put16(udp_header+6,0);
 udp_header[8]='r';udp_header[9]='s';udp_header[10]='p';
 queue_frame(udp_response,sizeof(udp_response));processed=0;(void)network::interface::poll(4,&processed);
 u8 udp_received[8]{};u16 udp_received_size=0;network::interface::SocketAddress udp_source{};
 ok&=expect(network::interface::socket_receive(99,udp_socket,udp_received,sizeof(udp_received),
      &udp_received_size,&udp_source)==network::interface::Status::Success&&udp_received_size==3&&
      udp_received[0]=='r'&&udp_received[1]=='s'&&udp_received[2]=='p'&&udp_source.port==9000,
      "UDP socket receives datagram and source address");
 ok&=expect(network::interface::socket_close(99,udp_socket)==network::interface::Status::Success,
      "UDP socket close and unbind");
 u32 tcp_listener=0;
 ok&=expect(network::interface::socket_open(99,network::interface::SocketFamily::IPv4,
      network::interface::SocketType::Stream,&tcp_listener)==network::interface::Status::Success&&
      network::interface::socket_bind(99,tcp_listener,4243)==network::interface::Status::Success&&
      network::interface::socket_listen(99,tcp_listener)==network::interface::Status::Success,
      "process-owned TCP listener creation");
 u8 socket_syn[54]{};build_tcp_frame(socket_syn,peer_ip,local_ip,50002,4243,0x5000,0,0x02);
 queue_frame(socket_syn,sizeof(socket_syn));processed=0;(void)network::interface::poll(4,&processed);
 const u32 socket_synack=read_be32(transmitted_frame+38);
 u8 socket_ack[54]{};build_tcp_frame(socket_ack,peer_ip,local_ip,50002,4243,
      0x5001,socket_synack+1,0x10);
 queue_frame(socket_ack,sizeof(socket_ack));processed=0;(void)network::interface::poll(4,&processed);
 u32 accepted_socket=0;
 ok&=expect(network::interface::socket_accept(99,tcp_listener,&accepted_socket)==
      network::interface::Status::Success&&accepted_socket!=0,
      "TCP listener accepts established process socket");
 const u8 socket_payload[3]={'t','c','p'};
 u8 socket_data[14+20+20+3]{};
 const u16 socket_data_size=build_tcp_payload_frame(socket_data,peer_ip,local_ip,50002,4243,
      0x5001,socket_synack+1,0x18,socket_payload,sizeof(socket_payload));
 queue_frame(socket_data,socket_data_size);processed=0;(void)network::interface::poll(4,&processed);
 u8 socket_received[8]{};u16 socket_received_size=0;
 ok&=expect(network::interface::socket_receive(99,accepted_socket,socket_received,
      sizeof(socket_received),&socket_received_size,nullptr)==network::interface::Status::Success&&
      socket_received_size==3&&socket_received[0]=='t'&&socket_received[2]=='p',
      "accepted TCP socket receives stream data");
 const u8 socket_reply[2]={'o','k'};
 ok&=expect(network::interface::socket_send(99,accepted_socket,socket_reply,sizeof(socket_reply))==
      network::interface::Status::Success,"accepted TCP socket transmits stream data");
 u8 full_segment[1460]{};
 u8 fill_frame[14+20+20+1460]{};
 u32 receive_sequence=0x5004;
 for(u32 chunk=0;chunk<12;++chunk) {
     const u16 chunk_size=chunk<11?1460:324;
     const u16 frame_size=build_tcp_payload_frame(fill_frame,peer_ip,local_ip,50002,4243,
         receive_sequence,socket_synack+3,0x18,full_segment,chunk_size);
     queue_frame(fill_frame,frame_size);processed=0;(void)network::interface::poll(4,&processed);
     receive_sequence+=chunk_size;
 }
 ok&=expect(read_be16(transmitted_frame+48)==0,
      "TCP socket advertises zero receive window when its stream buffer is full");
 u8 drained[16384]{};u16 drained_size=0;
 ok&=expect(network::interface::socket_receive(99,accepted_socket,drained,sizeof(drained),
      &drained_size,nullptr)==network::interface::Status::Success&&drained_size==16384,
      "TCP socket drains the full receive queue");
 test_ticks++;processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(read_be16(transmitted_frame+48)==4096,
      "TCP socket advertises reopened receive window after application read");
 u8 peer_fin[54]{};
 build_tcp_frame(peer_fin,peer_ip,local_ip,50002,4243,receive_sequence,socket_synack+3,0x11);
 queue_frame(peer_fin,sizeof(peer_fin));processed=0;(void)network::interface::poll(4,&processed);
 u16 eof_size=99;
 ok&=expect(network::interface::socket_receive(99,accepted_socket,drained,sizeof(drained),
      &eof_size,nullptr)==network::interface::Status::Success&&eof_size==0,
      "TCP peer FIN is exposed to the socket as end-of-stream");
 ok&=expect(network::interface::socket_send(99,accepted_socket,socket_reply,sizeof(socket_reply))==
      network::interface::Status::Success,
      "TCP socket can still send after peer half-close");
 ok&=expect(network::interface::socket_shutdown_write(99,accepted_socket)==network::interface::Status::Success&&
      (transmitted_frame[47]&0x01U),
      "TCP socket performs local write-half shutdown with FIN");
 ok&=expect(network::interface::socket_close(99,accepted_socket)==network::interface::Status::Success&&
      network::interface::socket_close(99,tcp_listener)==network::interface::Status::Success,
      "TCP accepted socket and listener close cleanly");
 u32 tcp_client=0;
 ok&=expect(network::interface::socket_open(99,network::interface::SocketFamily::IPv4,
      network::interface::SocketType::Stream,&tcp_client)==network::interface::Status::Success&&
      network::interface::socket_bind(99,tcp_client,4244)==network::interface::Status::Success,
      "outbound TCP client socket creation");
 network::interface::SocketAddress tcp_server{};tcp_server.family=network::interface::SocketFamily::IPv4;
 tcp_server.ipv4=peer_ip;tcp_server.port=9001;
 ok&=expect(network::interface::socket_connect(99,tcp_client,&tcp_server)==
      network::interface::Status::Pending&&transmitted_frame[47]==0x02,
      "outbound TCP socket starts SYN handshake");
 const u32 client_syn_sequence=read_be32(transmitted_frame+38);
 u8 client_synack[54]{};build_tcp_frame(client_synack,peer_ip,local_ip,9001,4244,
      0x7000,client_syn_sequence+1,0x12);
 queue_frame(client_synack,sizeof(client_synack));processed=0;(void)network::interface::poll(4,&processed);
 const u8 client_payload[3]={'c','l','i'};
 ok&=expect(network::interface::socket_send(99,tcp_client,client_payload,sizeof(client_payload))==
      network::interface::Status::Success&&transmitted_frame[47]==0x18,
      "outbound TCP socket sends after SYN-ACK");
 u8 client_ack[54]{};build_tcp_frame(client_ack,peer_ip,local_ip,9001,4244,
      0x7001,client_syn_sequence+4,0x10);
 queue_frame(client_ack,sizeof(client_ack));processed=0;(void)network::interface::poll(4,&processed);
 const u8 server_payload[3]={'s','r','v'};
 u8 client_data[14+20+20+3]{};
 const u16 client_data_size=build_tcp_payload_frame(client_data,peer_ip,local_ip,9001,4244,
      0x7001,client_syn_sequence+4,0x18,server_payload,sizeof(server_payload));
 queue_frame(client_data,client_data_size);processed=0;(void)network::interface::poll(4,&processed);
 u8 client_received[8]{};u16 client_received_size=0;
 ok&=expect(network::interface::socket_receive(99,tcp_client,client_received,
      sizeof(client_received),&client_received_size,nullptr)==network::interface::Status::Success&&
      client_received_size==3&&client_received[0]=='s'&&client_received[2]=='v',
      "outbound TCP socket receives stream data");
 ok&=expect(network::interface::socket_close(99,tcp_client)==network::interface::Status::Success,
      "outbound TCP socket closes cleanly");
 u32 next_hop4=0;
 ok&=expect(network::interface::add_ipv4_route(0x0A000000U,0xFFFFFF00U,0,10)==
      network::interface::Status::Success&&
      network::interface::add_ipv4_route(0,0,0x0A0000FEU,100)==network::interface::Status::Success&&
      network::interface::add_ipv4_route(0x08080800U,0xFFFFFF00U,0x0A0000FDU,50)==
      network::interface::Status::Success,"IPv4 connected, default and specific route insertion");
 ok&=expect(network::interface::lookup_ipv4_route(0x0A000002U,&next_hop4)&&next_hop4==0x0A000002U,
      "IPv4 longest-prefix connected route selection");
 ok&=expect(network::interface::lookup_ipv4_route(0x08080808U,&next_hop4)&&next_hop4==0x0A0000FDU,
      "IPv4 longest-prefix specific gateway selection");
 ok&=expect(network::interface::lookup_ipv4_route(0x01010101U,&next_hop4)&&next_hop4==0x0A0000FEU,
      "IPv4 default gateway selection");
 network::MacAddress unresolved_gateway{};
 const auto gateway_resolution=network::interface::resolve_ipv4_neighbor(0x01010101U,&unresolved_gateway);
 ok&=expect(gateway_resolution==network::interface::Status::Pending&&transmitted_length==42&&
      read_be32(transmitted_frame+38)==0x0A0000FEU,
      "IPv4 neighbor discovery resolves the route gateway instead of the remote host");
 ok&=expect(network::interface::add_ipv4_route(0x0A000000U,0xFF00FF00U,0,10)==
      network::interface::Status::InvalidArgument,"IPv4 non-contiguous route mask rejection");
 const u8 router6[16]={0xFE,0x80,0,0,0,0,0,0,0,0,0,0,0,0,0,1};
 const u8 all_nodes6[16]={0xFF,0x02,0,0,0,0,0,0,0,0,0,0,0,0,0,1};
 const u8 advertised_prefix6[16]={0x20,0x01,0x0D,0xB8,0,2,0,0,0,0,0,0,0,0,0,0};
 u8 router_advertisement[14+40+56]{};
 const u8 all_nodes_mac[6]={0x33,0x33,0,0,0,1};
 for(u32 i=0;i<6;++i){router_advertisement[i]=all_nodes_mac[i];router_advertisement[6+i]=peer_mac.bytes[i];}
 put16(router_advertisement+12,0x86DD);
 u8* ra_ip=router_advertisement+14;ra_ip[0]=0x60;put16(ra_ip+4,56);ra_ip[6]=58;ra_ip[7]=255;
 for(u32 i=0;i<16;++i){ra_ip[8+i]=router6[i];ra_ip[24+i]=all_nodes6[i];}
 u8* ra=ra_ip+40;ra[0]=134;ra[1]=0;ra[4]=64;put16(ra+6,1);
 ra[16]=1;ra[17]=1;for(u32 i=0;i<6;++i)ra[18+i]=peer_mac.bytes[i];
 ra[24]=3;ra[25]=4;ra[26]=64;ra[27]=0xC0;put32(ra+28,60);put32(ra+32,30);
 for(u32 i=0;i<16;++i)ra[40+i]=advertised_prefix6[i];
 put16(ra+2,ipv6_checksum(router6,all_nodes6,ra,56,58));
 queue_frame(router_advertisement,sizeof(router_advertisement));processed=0;
 (void)network::interface::poll(4,&processed);
 u8 expected_slaac[16]{};
 for(u32 i=0;i<8;++i) expected_slaac[i]=advertised_prefix6[i];
 expected_slaac[8]=static_cast<u8>(device_mac.bytes[0]^0x02U);
 expected_slaac[9]=device_mac.bytes[1];expected_slaac[10]=device_mac.bytes[2];
 expected_slaac[11]=0xFF;expected_slaac[12]=0xFE;
 expected_slaac[13]=device_mac.bytes[3];expected_slaac[14]=device_mac.bytes[4];expected_slaac[15]=device_mac.bytes[5];
 bool dad_source_zero=true;for(u32 i=0;i<16;++i) if(transmitted_frame[22+i]) dad_source_zero=false;
 bool dad_target_matches=transmitted_frame[54]==135;
 for(u32 i=0;i<16;++i) if(transmitted_frame[62+i]!=expected_slaac[i]) dad_target_matches=false;
 ok&=expect(dad_source_zero&&dad_target_matches,
      "IPv6 autonomous prefix starts Duplicate Address Detection with an unspecified-source NS");
 u8 route6_next_hop[16]{};
 const u8 outside6[16]={0x20,0x01,0x0D,0xB8,0,3,0,0,0,0,0,0,0,0,0,1};
 bool route6_default_matches=network::interface::lookup_ipv6_route(outside6,route6_next_hop);
 for(u32 i=0;i<16;++i) if(route6_next_hop[i]!=router6[i]) route6_default_matches=false;
 ok&=expect(route6_default_matches,"IPv6 router advertisement installs expiring default route");
 const u8 onlink6[16]={0x20,0x01,0x0D,0xB8,0,2,0,0,0,0,0,0,0,0,0x12,0x34};
 bool route6_onlink_matches=network::interface::lookup_ipv6_route(onlink6,route6_next_hop);
 for(u32 i=0;i<16;++i) if(route6_next_hop[i]!=onlink6[i]) route6_onlink_matches=false;
 ok&=expect(route6_onlink_matches,"IPv6 router advertisement installs on-link prefix route");
 network::MacAddress router_mac{};
 bool router_mac_matches=network::interface::ipv6_neighbor_mac(router6,&router_mac);
 for(u32 i=0;i<6;++i) if(router_mac.bytes[i]!=peer_mac.bytes[i]) router_mac_matches=false;
 ok&=expect(router_mac_matches,"IPv6 router advertisement populates neighbor link-layer cache");
 test_ticks+=101;processed=0;(void)network::interface::poll(4,&processed);
 const u8 slaac_payload[1]={'s'};
 ok&=expect(network::interface::send_udp_ipv6(outside6,peer_mac,5353,5353,slaac_payload,1)==
      network::interface::Status::Success&&
      network::parse_ethernet(transmitted_frame,transmitted_length,&ethernet)==network::Status::Success&&
      network::parse_ipv6(ethernet.payload,ethernet.payload_size,&out6)==network::Status::Success,
      "SLAAC address becomes available after DAD");
 bool slaac_source_matches=true;
 for(u32 i=0;i<16;++i) if(out6.source[i]!=expected_slaac[i]) slaac_source_matches=false;
 ok&=expect(slaac_source_matches,"SLAAC address is selected for global IPv6 traffic");
 bool route6_expired=network::interface::lookup_ipv6_route(outside6,route6_next_hop);
 for(u32 i=0;i<16;++i) if(route6_next_hop[i]!=outside6[i]) route6_expired=false;
 ok&=expect(route6_expired,"IPv6 router and prefix routes expire at advertised lifetimes");
 bool prefix6_still_valid=network::interface::lookup_ipv6_route(onlink6,route6_next_hop);
 for(u32 i=0;i<16;++i) if(route6_next_hop[i]!=onlink6[i]) prefix6_still_valid=false;
 ok&=expect(prefix6_still_valid,"IPv6 on-link prefix remains valid after shorter router lifetime");
 test_ticks+=6000;processed=0;(void)network::interface::poll(4,&processed);
 bool prefix6_expired=network::interface::lookup_ipv6_route(onlink6,route6_next_hop);
 for(u32 i=0;i<16;++i) if(route6_next_hop[i]!=onlink6[i]) prefix6_expired=false;
 ok&=expect(prefix6_expired,"IPv6 on-link prefix route expires with PIO valid lifetime");
 const u8 duplicate_prefix6[16]={0x20,0x01,0x0D,0xB8,0,3,0,0,0,0,0,0,0,0,0,0};
 u8 duplicate_ra_frame[14+40+56]{};
 for(u32 i=0;i<6;++i){duplicate_ra_frame[i]=all_nodes_mac[i];duplicate_ra_frame[6+i]=peer_mac.bytes[i];}
 put16(duplicate_ra_frame+12,0x86DD);
 u8* duplicate_ra_ip=duplicate_ra_frame+14;duplicate_ra_ip[0]=0x60;put16(duplicate_ra_ip+4,56);
 duplicate_ra_ip[6]=58;duplicate_ra_ip[7]=255;
 for(u32 i=0;i<16;++i){duplicate_ra_ip[8+i]=router6[i];duplicate_ra_ip[24+i]=all_nodes6[i];}
 u8* duplicate_ra=duplicate_ra_ip+40;duplicate_ra[0]=134;duplicate_ra[4]=64;put16(duplicate_ra+6,1);
 duplicate_ra[16]=1;duplicate_ra[17]=1;for(u32 i=0;i<6;++i)duplicate_ra[18+i]=peer_mac.bytes[i];
 duplicate_ra[24]=3;duplicate_ra[25]=4;duplicate_ra[26]=64;duplicate_ra[27]=0xC0;
 put32(duplicate_ra+28,60);put32(duplicate_ra+32,30);
 for(u32 i=0;i<16;++i)duplicate_ra[40+i]=duplicate_prefix6[i];
 put16(duplicate_ra+2,ipv6_checksum(router6,all_nodes6,duplicate_ra,56,58));
 queue_frame(duplicate_ra_frame,sizeof(duplicate_ra_frame));processed=0;(void)network::interface::poll(4,&processed);
 u8 duplicate_candidate[16]{};
 for(u32 i=0;i<8;++i)duplicate_candidate[i]=duplicate_prefix6[i];
 duplicate_candidate[8]=static_cast<u8>(device_mac.bytes[0]^0x02U);
 duplicate_candidate[9]=device_mac.bytes[1];duplicate_candidate[10]=device_mac.bytes[2];
 duplicate_candidate[11]=0xFF;duplicate_candidate[12]=0xFE;
 duplicate_candidate[13]=device_mac.bytes[3];duplicate_candidate[14]=device_mac.bytes[4];duplicate_candidate[15]=device_mac.bytes[5];
 u8 duplicate_na[32]{};duplicate_na[0]=136;duplicate_na[4]=0x20;
 for(u32 i=0;i<16;++i)duplicate_na[8+i]=duplicate_candidate[i];
 duplicate_na[24]=2;duplicate_na[25]=1;for(u32 i=0;i<6;++i)duplicate_na[26+i]=peer_mac.bytes[i];
 put16(duplicate_na+2,ipv6_checksum(router6,all_nodes6,duplicate_na,sizeof(duplicate_na),58));
 u8 duplicate_na_frame[14+40+32]{};
 const u16 duplicate_na_size=build_ipv6_frame(duplicate_na_frame,network::MacAddress{{0x33,0x33,0,0,0,1}},peer_mac,
       router6,all_nodes6,58,duplicate_na,sizeof(duplicate_na));
 queue_frame(duplicate_na_frame,duplicate_na_size);processed=0;(void)network::interface::poll(4,&processed);
 test_ticks+=101;processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(network::interface::send_udp_ipv6(outside6,peer_mac,5353,5353,slaac_payload,1)==
       network::interface::Status::Success&&
       network::parse_ethernet(transmitted_frame,transmitted_length,&ethernet)==network::Status::Success&&
       network::parse_ipv6(ethernet.payload,ethernet.payload_size,&out6)==network::Status::Success,
       "duplicate IPv6 address is not installed after failed DAD");
 bool fallback_ipv6_source=true;
 for(u32 i=0;i<16;++i) if(out6.source[i]!=local6[i]) fallback_ipv6_source=false;
 ok&=expect(fallback_ipv6_source,"IPv6 source selection falls back after DAD detects a duplicate");
 u32 orphan_socket=0;
 ok&=expect(network::interface::socket_open(100,network::interface::SocketFamily::IPv4,
      network::interface::SocketType::Datagram,&orphan_socket)==network::interface::Status::Success&&
      network::interface::socket_bind(100,orphan_socket,5566)==network::interface::Status::Success,
      "create process-owned socket for teardown test");
 ok&=expect(network::interface::close_process_sockets(100)==1&&
      network::interface::socket_close(100,orphan_socket)==network::interface::Status::Unsupported,
      "process teardown releases all owned sockets and UDP bindings");
 return ok?0:1;
}
