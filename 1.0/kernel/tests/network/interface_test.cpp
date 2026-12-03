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
u8 transmitted_frame[2048]{};
u16 transmitted_length = 0;
const network::MacAddress device_mac{{0x02,0,0,0,0,1}};
const network::MacAddress peer_mac{{0x02,0,0,0,0,2}};
void put16(u8* p,u16 v){p[0]=static_cast<u8>(v>>8);p[1]=static_cast<u8>(v);}
void put32(u8* p,u32 v){p[0]=static_cast<u8>(v>>24);p[1]=static_cast<u8>(v>>16);p[2]=static_cast<u8>(v>>8);p[3]=static_cast<u8>(v);}
bool expect(bool value,const char* message){if(!value)std::fprintf(stderr,"FAIL: %s\n",message);return value;}
void queue_frame(const u8* bytes,u16 length){for(u16 i=0;i<length;++i)receive_frame[i]=bytes[i];receive_length=length;receive_pending=true;}
}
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
 return ok?0:1;
}
