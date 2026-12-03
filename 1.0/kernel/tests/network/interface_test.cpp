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
void tcp_handler(u16,u32,u16,const u8*,u16,void*) {}
u32 read_be32(const u8* p){return (static_cast<u32>(p[0])<<24)|(static_cast<u32>(p[1])<<16)|(static_cast<u32>(p[2])<<8)|p[3];}
void build_tcp_frame(u8* frame,u32 source_ip,u32 destination_ip,u16 source_port,
                     u16 destination_port,u32 sequence,u32 acknowledgement,u8 flags,u16 window=4096) {
    for(u32 i=0;i<6;++i){frame[i]=device_mac.bytes[i];frame[6+i]=peer_mac.bytes[i];}
    put16(frame+12,0x0800);
    u8* ip=frame+14; u8* tcp=ip+20;
    ip[0]=0x45; put16(ip+2,40); put16(ip+4,19); put16(ip+6,0x4000);
    ip[8]=64; ip[9]=6; put32(ip+12,source_ip); put32(ip+16,destination_ip);
    put16(tcp,source_port);put16(tcp+2,destination_port);
    put32(tcp+4,sequence);put32(tcp+8,acknowledgement);
    tcp[12]=0x50;tcp[13]=flags;put16(tcp+14,window);put16(tcp+16,0);put16(tcp+18,0);
    u8 pseudo[32]{};put32(pseudo,source_ip);put32(pseudo+4,destination_ip);
    pseudo[9]=6;put16(pseudo+10,20);
    for(u32 i=0;i<20;++i)pseudo[12+i]=tcp[i];
    put16(tcp+16,network::checksum(pseudo,sizeof(pseudo)));
    put16(ip+10,network::checksum(ip,20));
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
 ok&=expect(network::interface::initialize(local_ip),"network interface initialization");
 u8 arp[42]{};for(u32 i=0;i<6;++i){arp[i]=0xFF;arp[6+i]=peer_mac.bytes[i];}put16(arp+12,0x0806);
 network::MacAddress zero{};
 ok&=expect(network::build_arp_ipv4(arp+14,28,1,peer_mac,peer_ip,zero,local_ip)==network::StackStatus::Success,"build ARP request");
 queue_frame(arp,sizeof(arp));u32 processed=0;
 ok&=expect(network::interface::poll(4,&processed)==network::interface::Status::Success&&processed==1,"process ARP request");
 network::EthernetFrame ethernet{};network::ArpIpv4Packet reply{};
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
 ok&=expect(stats.arp_replies==1&&stats.icmp_replies==1&&stats.frames_received==2&&stats.frames_sent==2,"network interface statistics");

 std::fprintf(stderr,"TCP_STAGE_LISTENER\\n");
 ok&=expect(network::interface::listen_tcp(4242,tcp_handler,nullptr)==network::interface::Status::Success,
            "register TCP listener");
 u8 syn[54]{};build_tcp_frame(syn,peer_ip,local_ip,50000,4242,0x1000,0,0x02);
 std::fprintf(stderr,"TCP_STAGE_SYN\\n");
 queue_frame(syn,sizeof(syn));processed=0;
 ok&=expect(network::interface::poll(4,&processed)==network::interface::Status::Success&&processed==1,
            "process TCP SYN");
 ok&=expect(transmitted_length==54&&transmitted_frame[47]==0x12,"transmit TCP SYN ACK");
 std::fprintf(stderr,"TCP_STAGE_SYNACK\\n");
 const u32 first_synack_sequence=read_be32(transmitted_frame+38);
 test_ticks=50;processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(network::interface::statistics().tcp_retransmissions==1,
            "retransmit unacknowledged SYN ACK");
 for(u32 retry=2;retry<=5;++retry) {
     test_ticks=static_cast<u64>(retry)*50;processed=0;(void)network::interface::poll(4,&processed);
 }
 test_ticks=300;processed=0;(void)network::interface::poll(4,&processed);
 std::fprintf(stderr,"TCP_STAGE_TIMEOUT\\n");
 ok&=expect(network::interface::statistics().tcp_retransmissions==5&&
            network::interface::statistics().tcp_timeouts==1,
            "bound TCP retries and expire stalled handshake");
 std::fprintf(stderr,"TCP_STAGE_SECOND_SYN\\n");
 u8 syn2[54]{};build_tcp_frame(syn2,peer_ip,local_ip,50001,4242,0x2000,0,0x02);
 queue_frame(syn2,sizeof(syn2));processed=0;(void)network::interface::poll(4,&processed);
 const u32 second_synack_sequence=read_be32(transmitted_frame+38);
 u8 ack[54]{};build_tcp_frame(ack,peer_ip,local_ip,50001,4242,0x2001,
                               second_synack_sequence+1,0x10);
 queue_frame(ack,sizeof(ack));processed=0;(void)network::interface::poll(4,&processed);
 std::fprintf(stderr,"TCP_STAGE_HANDSHAKE\\n");
 ok&=expect(network::interface::tcp_connection_count()==1,"complete TCP three-way handshake");
 std::fprintf(stderr,"TCP_STAGE_SEND\\n");
 const u8 payload[3]={'a','b','c'};
 ok&=expect(network::interface::send_tcp(4242,peer_ip,50001,payload,3)==
            network::interface::Status::Success,"send TCP payload");
 const u32 data_sequence=read_be32(transmitted_frame+38);
 test_ticks=350;processed=0;(void)network::interface::poll(4,&processed);
 std::fprintf(stderr,"TCP_STAGE_RETX\\n");
 ok&=expect(network::interface::statistics().tcp_retransmissions==6&&
            read_be32(transmitted_frame+38)==data_sequence,
            "retransmit unacknowledged TCP data with stable sequence");
 u8 data_ack[54]{};build_tcp_frame(data_ack,peer_ip,local_ip,50001,4242,0x2001,
                                    data_sequence+3,0x10);
 queue_frame(data_ack,sizeof(data_ack));processed=0;(void)network::interface::poll(4,&processed);
 test_ticks=400;processed=0;(void)network::interface::poll(4,&processed);
 std::fprintf(stderr,"TCP_STAGE_ACKED\\n");
 ok&=expect(network::interface::statistics().tcp_retransmissions==6,
            "stop TCP retransmission after acknowledgement");
 u8 zero_window[54]{};build_tcp_frame(zero_window,peer_ip,local_ip,50001,4242,0x2001,
                                           data_sequence+3,0x10,0);
 queue_frame(zero_window,sizeof(zero_window));processed=0;(void)network::interface::poll(4,&processed);
 ok&=expect(network::interface::send_tcp(4242,peer_ip,50001,payload,1)==
            network::interface::Status::Unsupported,"respect zero TCP receive window");
 ok&=expect(first_synack_sequence!=second_synack_sequence,"TCP connection sequence numbers vary");
 return ok?0:1;
}
