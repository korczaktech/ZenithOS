#include <zenith/network/packet.hpp>
#include <zenith/network/stack.hpp>
#include <zenith/audio/pcm.hpp>
#include <zenith/usb/descriptors.hpp>
#include <zenith/power/acpi.hpp>
#include <zenith/mm/virtual.hpp>
#include <zenith/smp/topology.hpp>
#include <cstdio>
namespace zenith::mm::virtual_memory {
bool map_kernel_mmio_page(u64,u64) { return false; }
bool unmap_kernel_mmio_page(u64,u64*) { return false; }
}
using namespace zenith;
static bool expect(bool v,const char* m){if(!v)std::fprintf(stderr,"FAIL: %s\n",m);return v;}
static u32 processors=0,ioapics=0;
static bool cpu_cb(void*,const power::acpi::Processor& p){if(p.enabled)++processors;return true;}
static bool io_cb(void*,const power::acpi::IoApic& a){if(a.address)++ioapics;return true;}
static bool reset_write_seen=false;
static bool reset_writer(void*,const power::acpi::GenericAddress& reg,u64 value){
 reset_write_seen=reg.address_space==1&&reg.address==0xCF9&&reg.bit_width==8&&value==6;
 return reset_write_seen;
}
struct SleepRegisterFixture { u64 a=1; u64 b=1; bool wrote_a=false; bool wrote_b=false; };
static bool sleep_reader(void* context,const power::acpi::GenericAddress& reg,u64* value) {
 auto* fixture=static_cast<SleepRegisterFixture*>(context);
 if(!fixture||!value)return false;
 if(reg.address==0x404){*value=fixture->a;return true;}
 if(reg.address==0x408){*value=fixture->b;return true;}
 return false;
}
static bool sleep_writer(void* context,const power::acpi::GenericAddress& reg,u64 value) {
 auto* fixture=static_cast<SleepRegisterFixture*>(context);
 if(!fixture)return false;
 if(reg.address==0x404){fixture->a=value;fixture->wrote_a=true;return true;}
 if(reg.address==0x408){fixture->b=value;fixture->wrote_b=true;return true;}
 return false;
}
int main(){
 bool ok=true;
 ok&=expect(audio::mix_s16_saturating(30000,10000,100)==32767,"PCM mixer positive saturation");
 ok&=expect(audio::mix_s16_saturating(-30000,-10000,100)==-32768,"PCM mixer negative saturation");
 ok&=expect(audio::mix_s16_saturating(1000,1000,50)==1500,"PCM mixer gain scaling");
 ok&=expect(audio::mix_s16_saturating(-1234,30000,0)==-1234,"PCM mixer muted input");
 u8 eth[14+20+8+3]{}; eth[12]=0x08;eth[13]=0x00;u8* ip=eth+14;ip[0]=0x45;ip[2]=0;ip[3]=31;ip[8]=64;ip[9]=17;ip[12]=10;ip[15]=1;ip[16]=10;ip[19]=2;
 u8* udp=ip+20;udp[0]=0x04;udp[1]=0xD2;udp[2]=0x00;udp[3]=0x35;udp[4]=0;udp[5]=11;udp[8]='a';udp[9]='b';udp[10]='c';
 const u16 sum=network::checksum(ip,20);ip[10]=static_cast<u8>(sum>>8);ip[11]=static_cast<u8>(sum);
 network::EthernetFrame ef{};network::Ipv4Packet packet{};network::UdpDatagram datagram{};
 ok&=expect(network::parse_ethernet(eth,sizeof(eth),&ef)==network::Status::Success&&ef.ether_type==0x0800,"Ethernet frame");
 ok&=expect(network::parse_ipv4(ef.payload,ef.payload_size,true,&packet)==network::Status::Success&&packet.protocol==17,"IPv4 validation/checksum");
 ok&=expect(network::parse_udp(packet.payload,packet.payload_size,&datagram)==network::Status::Success&&datagram.destination_port==53&&datagram.payload_size==3,"UDP datagram");
 u8 ipv6[40+8+11]{};ipv6[0]=0x60;ipv6[4]=0;ipv6[5]=19;ipv6[6]=0;ipv6[7]=64;ipv6[8]=0x20;ipv6[23]=1;ipv6[24]=0x20;ipv6[39]=2;
 ipv6[40]=17;ipv6[41]=0;ipv6[48]=0x12;ipv6[49]=0x34;ipv6[50]=0;ipv6[51]=53;ipv6[52]=0;ipv6[53]=11;ipv6[56]='v';ipv6[57]='6';ipv6[58]='!';
 network::Ipv6Packet ipv6_packet{};ok&=expect(network::parse_ipv6(ipv6,sizeof(ipv6),&ipv6_packet)==network::Status::Success&&ipv6_packet.next_header==17&&ipv6_packet.payload_size==11&&ipv6_packet.source[0]==0x20&&ipv6_packet.destination[15]==2,"IPv6 hop-by-hop extension parsing");
 u8 udp6[11]={0x12,0x34,0x00,0x35,0x00,0x0B,0,0,'v','6','!'};u8 pseudo6[40+11]{};for(u32 i=0;i<16;++i){pseudo6[i]=ipv6[8+i];pseudo6[16+i]=ipv6[24+i];}pseudo6[35]=11;pseudo6[39]=17;for(u32 i=0;i<11;++i)pseudo6[40+i]=udp6[i];u16 udp6_sum=network::checksum(pseudo6,sizeof(pseudo6));if(!udp6_sum)udp6_sum=0xFFFF;udp6[6]=static_cast<u8>(udp6_sum>>8);udp6[7]=static_cast<u8>(udp6_sum);
 ok&=expect(network::verify_udp_ipv6_checksum(ipv6+8,ipv6+24,udp6,sizeof(udp6)),"UDP IPv6 pseudo-header checksum");udp6[10]^=1;ok&=expect(!network::verify_udp_ipv6_checksum(ipv6+8,ipv6+24,udp6,sizeof(udp6)),"UDP IPv6 invalid checksum rejection");
 u8 tcp6[20]{};tcp6[12]=0x50;u8 tcp6_pseudo[60]{};for(u32 i=0;i<16;++i){tcp6_pseudo[i]=ipv6[8+i];tcp6_pseudo[16+i]=ipv6[24+i];}tcp6_pseudo[35]=20;tcp6_pseudo[39]=6;for(u32 i=0;i<20;++i)tcp6_pseudo[40+i]=tcp6[i];u16 tcp6_sum=network::checksum(tcp6_pseudo,sizeof(tcp6_pseudo));tcp6[16]=static_cast<u8>(tcp6_sum>>8);tcp6[17]=static_cast<u8>(tcp6_sum);
 ok&=expect(network::verify_tcp_ipv6_checksum(ipv6+8,ipv6+24,tcp6,sizeof(tcp6)),"TCP IPv6 pseudo-header checksum");tcp6[19]^=1;ok&=expect(!network::verify_tcp_ipv6_checksum(ipv6+8,ipv6+24,tcp6,sizeof(tcp6)),"TCP IPv6 invalid checksum rejection");
 ipv6[5]=16;ipv6[6]=44;ipv6[40]=17;ipv6[42]=0;ipv6[43]=8;
 ok&=expect(network::parse_ipv6(ipv6,sizeof(ipv6),&ipv6_packet)==network::Status::Unsupported,"IPv6 fragmented datagram rejected without reassembly");
 ipv6[6]=17;ipv6[5]=19;ipv6[0]=0x40;
 ok&=expect(network::parse_ipv6(ipv6,sizeof(ipv6),&ipv6_packet)==network::Status::Malformed,"IPv6 version validation");
 ip[10]^=1;ok&=expect(network::parse_ipv4(ip,31,true,&packet)==network::Status::ChecksumError,"IPv4 checksum rejection");
 u8 arp[28]{};network::MacAddress sm{{0x02,0,0,0,0,1}},tm{{0x02,0,0,0,0,2}};network::ArpIpv4Packet arp_packet{};
 ok&=expect(network::build_arp_ipv4(arp,sizeof(arp),1,sm,0x0A000001,tm,0x0A000002)==network::StackStatus::Success,"ARP request build");
 ok&=expect(network::parse_arp_ipv4(arp,sizeof(arp),&arp_packet)==network::StackStatus::Success&&arp_packet.sender_ipv4==0x0A000001&&arp_packet.target_ipv4==0x0A000002,"ARP IPv4 parse");
 arp[5]=16;ok&=expect(network::parse_arp_ipv4(arp,sizeof(arp),&arp_packet)==network::StackStatus::Unsupported,"ARP hardware format rejection");arp[5]=4;
 u8 icmp_request[11]={8,0,0,0,0x12,0x34,0,7,'p','i','n'};u16 icmp_sum=network::checksum(icmp_request,sizeof(icmp_request));icmp_request[2]=static_cast<u8>(icmp_sum>>8);icmp_request[3]=static_cast<u8>(icmp_sum);
 network::Icmpv4Message icmp_message{};ok&=expect(network::parse_icmpv4(icmp_request,sizeof(icmp_request),&icmp_message)==network::StackStatus::Success&&icmp_message.type==8,"ICMP echo request parse");
 u8 icmp_reply[11]{};u64 icmp_written=0;ok&=expect(network::build_icmpv4_echo_reply(icmp_reply,sizeof(icmp_reply),icmp_message,&icmp_written)==network::StackStatus::Success&&icmp_written==11&&icmp_reply[0]==0&&network::checksum(icmp_reply,sizeof(icmp_reply))==0,"ICMP echo reply build/checksum");
 u8 tcp[24]{};tcp[0]=0x00;tcp[1]=0x50;tcp[2]=0x01;tcp[3]=0xBB;tcp[4]=0x12;tcp[7]=1;tcp[12]=0x60;tcp[13]=0x12;tcp[14]=0x20;
 network::TcpSegment tcp_segment{};ok&=expect(network::parse_tcp(tcp,sizeof(tcp),&tcp_segment)==network::StackStatus::Success&&tcp_segment.source_port==80&&tcp_segment.destination_port==443&&tcp_segment.flags==0x12,"TCP segment header parse");
 tcp[12]=0x40;ok&=expect(network::parse_tcp(tcp,sizeof(tcp),&tcp_segment)==network::StackStatus::Malformed,"TCP invalid data offset rejection");
 u8 tcp_options[20]={2,4,0x05,0xB4,3,3,7,4,2,8,10,0,0,0,1,0,0,0,2,0};
 network::TcpOptions parsed_options{};
 ok&=expect(network::parse_tcp_options(tcp_options,sizeof(tcp_options),&parsed_options)==network::StackStatus::Success&&
            parsed_options.has_mss&&parsed_options.maximum_segment_size==1460&&
            parsed_options.has_window_scale&&parsed_options.window_scale==7&&parsed_options.sack_permitted&&
            parsed_options.has_timestamps&&parsed_options.timestamp_value==1&&parsed_options.timestamp_echo==2,
            "TCP MSS, window scale, SACK-permitted and timestamp option parsing");
 u8 sack_options[12]={5,10,0,0,0,10,0,0,0,20,0,0};
 ok&=expect(network::parse_tcp_options(sack_options,sizeof(sack_options),&parsed_options)==network::StackStatus::Success&&
            parsed_options.sack_block_count==1&&parsed_options.sack_left[0]==10&&parsed_options.sack_right[0]==20,
            "TCP SACK block option parsing");
 u8 malformed_tcp_options[4]={2,3,0,0};
 ok&=expect(network::parse_tcp_options(malformed_tcp_options,sizeof(malformed_tcp_options),&parsed_options)==network::StackStatus::Malformed,
            "TCP malformed option length rejection");
 u8 truncated_tcp_options[4]={8,10,0,0};
 ok&=expect(network::parse_tcp_options(truncated_tcp_options,sizeof(truncated_tcp_options),&parsed_options)==network::StackStatus::Truncated,
            "TCP truncated option rejection");
 u8 invalid_sack_options[12]={5,10,0,0,0,20,0,0,0,10,0,0};
 ok&=expect(network::parse_tcp_options(invalid_sack_options,sizeof(invalid_sack_options),&parsed_options)==network::StackStatus::Malformed,
            "TCP invalid SACK block ordering rejection");
 u8 tcp_checksum_fixture[32]{};
 tcp_checksum_fixture[0]=10;tcp_checksum_fixture[3]=1;
 tcp_checksum_fixture[4]=10;tcp_checksum_fixture[7]=2;
 tcp_checksum_fixture[9]=6;tcp_checksum_fixture[11]=20;
 tcp_checksum_fixture[12]=0x00;tcp_checksum_fixture[13]=0x50;
 tcp_checksum_fixture[14]=0x01;tcp_checksum_fixture[15]=0xBB;
 tcp_checksum_fixture[24]=0x50;tcp_checksum_fixture[25]=0x18;
 tcp_checksum_fixture[26]=0x20;tcp_checksum_fixture[27]=0x00;
 const u16 tcp_sum=network::checksum(tcp_checksum_fixture,sizeof(tcp_checksum_fixture));
 tcp_checksum_fixture[28]=static_cast<u8>(tcp_sum>>8);tcp_checksum_fixture[29]=static_cast<u8>(tcp_sum);
 const u32 tcp_source=0x0A000001U,tcp_destination=0x0A000002U;
 ok&=expect(network::verify_tcp_ipv4_checksum(tcp_source,tcp_destination,
     tcp_checksum_fixture+12,20),"TCP IPv4 pseudo-header checksum");
 tcp_checksum_fixture[29]^=1;
 ok&=expect(!network::verify_tcp_ipv4_checksum(tcp_source,tcp_destination,
     tcp_checksum_fixture+12,20),"TCP invalid checksum rejection");


 u8 audio_storage[16]{};audio::RingBuffer ring{};ok&=expect(ring.initialize(audio_storage,sizeof(audio_storage),{48000,2,16}),"PCM initialization");
 i16 samples[6]={1,2,3,4,5,6};u64 count=0;ok&=expect(ring.write(samples,3,&count)==audio::Status::Success&&count==3,"PCM write");
 i16 output[6]{};ok&=expect(ring.read(output,3,&count)==audio::Status::Success&&output[5]==6&&ring.validate(),"PCM read/order");
 ok&=expect(ring.read(output,1,&count)==audio::Status::Empty&&count==0,"PCM underrun");
 i16 converted=0;const u8 pcm_u8_min[1]={0},pcm_u8_max[1]={255};
 ok&=expect(audio::convert_sample_to_s16(pcm_u8_min,audio::SampleEncoding::Unsigned8,&converted)&&converted==-32768,"PCM unsigned 8-bit minimum conversion");
 ok&=expect(audio::convert_sample_to_s16(pcm_u8_max,audio::SampleEncoding::Unsigned8,&converted)&&converted==32512,"PCM unsigned 8-bit maximum conversion");
 const u8 pcm_s16_min[2]={0,0x80},pcm_s16_max[2]={0xFF,0x7F};
 ok&=expect(audio::convert_sample_to_s16(pcm_s16_min,audio::SampleEncoding::Signed16,&converted)&&converted==-32768,"PCM signed 16-bit conversion");
 ok&=expect(audio::convert_sample_to_s16(pcm_s16_max,audio::SampleEncoding::Signed16,&converted)&&converted==32767,"PCM signed 16-bit maximum conversion");
 const u8 pcm_s24_min[3]={0,0,0x80},pcm_s24_max[3]={0xFF,0xFF,0x7F};
 ok&=expect(audio::convert_sample_to_s16(pcm_s24_min,audio::SampleEncoding::Signed24,&converted)&&converted==-32768,"PCM signed 24-bit sign extension");
 ok&=expect(audio::convert_sample_to_s16(pcm_s24_max,audio::SampleEncoding::Signed24,&converted)&&converted==32767,"PCM signed 24-bit maximum conversion");
 const u8 pcm_s32_min[4]={0,0,0,0x80},pcm_s32_max[4]={0xFF,0xFF,0xFF,0x7F};
 ok&=expect(audio::convert_sample_to_s16(pcm_s32_min,audio::SampleEncoding::Signed32,&converted)&&converted==-32768,"PCM signed 32-bit conversion");
 ok&=expect(audio::convert_sample_to_s16(pcm_s32_max,audio::SampleEncoding::Signed32,&converted)&&converted==32767,"PCM signed 32-bit maximum conversion");
 ok&=expect(!audio::convert_sample_to_s16(nullptr,audio::SampleEncoding::Signed16,&converted),"PCM rejects null conversion input");
 u8 config[]={9,2,25,0,1,1,0,0x80,50,9,4,0,0,1,0xFF,0,0,0,7,5,0x81,2,64,0,1};
 u32 dc=0,ic=0,ec=0;ok&=expect(usb::validate_configuration(config,sizeof(config),&dc,&ic,&ec)==usb::Status::Success&&dc==3&&ic==1&&ec==1,"USB configuration descriptors");
 config[13]=0;ok&=expect(usb::validate_configuration(config,sizeof(config),&dc,&ic,&ec)==usb::Status::Malformed,"USB endpoint count mismatch");
 u8 rsdp[36]{};const char sig[]="RSD PTR ";for(u32 i=0;i<8;++i)rsdp[i]=sig[i];rsdp[15]=2;rsdp[20]=36;
 rsdp[8]=static_cast<u8>(0U-power::acpi::checksum(rsdp,20));rsdp[32]=static_cast<u8>(0U-power::acpi::checksum(rsdp,36));
 power::acpi::RsdpInfo ri{};ok&=expect(power::acpi::validate_rsdp(rsdp,sizeof(rsdp),&ri)==power::acpi::Status::Success&&ri.revision==2,"ACPI RSDP checksums");
 rsdp[8]^=1;ok&=expect(power::acpi::validate_rsdp(rsdp,sizeof(rsdp),&ri)==power::acpi::Status::BadChecksum,"ACPI checksum rejection");
 u8 madt[64]{};madt[0]='A';madt[1]='P';madt[2]='I';madt[3]='C';madt[4]=64;madt[36]=0x00;madt[37]=0x00;madt[38]=0x00;madt[39]=0xFE;
 madt[44]=0;madt[45]=8;madt[46]=0;madt[47]=0;madt[48]=1;
 madt[52]=1;madt[53]=12;madt[54]=1;madt[56]=0x00;madt[57]=0x00;madt[58]=0xC0;madt[59]=0xFE;
 madt[9]=static_cast<u8>(0U-power::acpi::checksum(madt,sizeof(madt)));
 u32 pc=0,aic=0;processors=ioapics=0;
 ok&=expect(power::acpi::parse_madt(madt,sizeof(madt),cpu_cb,io_cb,nullptr,&pc,&aic)==power::acpi::Status::Success&&pc==1&&aic==1&&processors==1&&ioapics==1,"ACPI MADT processor and IOAPIC parsing");
 u8 fadt[129]{};fadt[0]='F';fadt[1]='A';fadt[2]='C';fadt[3]='P';fadt[4]=129;fadt[112]=0;fadt[113]=4;fadt[116]=1;fadt[117]=8;fadt[119]=1;fadt[120]=0xF9;fadt[121]=0x0C;fadt[128]=6;
 fadt[9]=static_cast<u8>(0U-power::acpi::checksum(fadt,sizeof(fadt)));
 power::acpi::FadtInfo fi{};ok&=expect(power::acpi::parse_fadt(fadt,sizeof(fadt),&fi)==power::acpi::Status::Success&&fi.reset_supported&&fi.reset_value==6,"ACPI FADT reset register parsing");
 reset_write_seen=false;ok&=expect(power::acpi::request_reset(fi,reset_writer,nullptr)==power::acpi::Status::Success&&reset_write_seen,"ACPI reset register dispatch");
 fadt[9]^=1;ok&=expect(power::acpi::parse_fadt(fadt,sizeof(fadt),&fi)==power::acpi::Status::BadChecksum,"ACPI FADT checksum rejection");
 power::acpi::FadtInfo mmio_reset=fi;mmio_reset.reset_supported=true;mmio_reset.reset_register.address_space=0;mmio_reset.reset_register.address=0xFEE00000;mmio_reset.reset_register.bit_width=8;
 ok&=expect(power::acpi::execute_platform_reset(mmio_reset)==power::acpi::Status::Malformed,"ACPI memory reset fails closed when MMIO mapping is unavailable");
 u8 fadt_sleep[196]{};fadt_sleep[0]='F';fadt_sleep[1]='A';fadt_sleep[2]='C';fadt_sleep[3]='P';fadt_sleep[4]=196;
 fadt_sleep[64]=0x04;fadt_sleep[65]=0x04;fadt_sleep[68]=0x08;fadt_sleep[69]=0x04;fadt_sleep[89]=2;
 fadt_sleep[9]=static_cast<u8>(0U-power::acpi::checksum(fadt_sleep,sizeof(fadt_sleep)));
 power::acpi::FadtInfo sleep_fadt{};
 ok&=expect(power::acpi::parse_fadt(fadt_sleep,sizeof(fadt_sleep),&sleep_fadt)==power::acpi::Status::Success&&sleep_fadt.sleep_control_supported&&sleep_fadt.pm1a_control.address==0x404&&sleep_fadt.pm1b_control.address==0x408,"ACPI PM1 control block parsing");
 SleepRegisterFixture sleep_registers{};
 ok&=expect(power::acpi::request_shutdown(sleep_fadt,5,5,sleep_reader,sleep_writer,&sleep_registers)==power::acpi::Status::Success&&sleep_registers.wrote_a&&sleep_registers.wrote_b,"ACPI S5 shutdown register dispatch");
 const u64 expected_sleep=(1ULL|(5ULL<<10)|(1ULL<<13));
 ok&=expect(sleep_registers.a==expected_sleep&&sleep_registers.b==expected_sleep,"ACPI shutdown preserves SCI enable and sets SLP_TYP/SLP_EN");
 power::acpi::FadtInfo memory_sleep=sleep_fadt;
 memory_sleep.pm1a_control.address_space=0;
 memory_sleep.pm1b_control.address_space=0;
 ok&=expect(power::acpi::execute_platform_shutdown(memory_sleep,5,5)==
            power::acpi::Status::Malformed,"ACPI memory PM1 shutdown fails closed without MMIO mapping");
 ok&=expect(power::acpi::request_shutdown(sleep_fadt,8,5,sleep_reader,sleep_writer,&sleep_registers)==power::acpi::Status::InvalidArgument,"ACPI rejects invalid sleep type");
 u8 aml_dsdt[160]{};aml_dsdt[0]='D';aml_dsdt[1]='S';aml_dsdt[2]='D';aml_dsdt[3]='T';
 u32 aml_pos=36;
 aml_dsdt[aml_pos++]=0x14;aml_dsdt[aml_pos++]=10;
 aml_dsdt[aml_pos++]='_';aml_dsdt[aml_pos++]='T';aml_dsdt[aml_pos++]='M';aml_dsdt[aml_pos++]='P';
 aml_dsdt[aml_pos++]=0;aml_dsdt[aml_pos++]=0xA4;aml_dsdt[aml_pos++]=0x0B;
 aml_dsdt[aml_pos++]=0xB8;aml_dsdt[aml_pos++]=0x0B;
 aml_dsdt[aml_pos++]=0x08;aml_dsdt[aml_pos++]='_';aml_dsdt[aml_pos++]='B';
 aml_dsdt[aml_pos++]='I';aml_dsdt[aml_pos++]='F';aml_dsdt[aml_pos++]=0x12;
 aml_dsdt[aml_pos++]=51;const u32 bif_count_offset=aml_pos;
 aml_dsdt[aml_pos++]=13;
 auto aml_integer=[&](u8 value){aml_dsdt[aml_pos++]=0x0A;aml_dsdt[aml_pos++]=value;};
 auto aml_string=[&](const char* value){aml_dsdt[aml_pos++]=0x0D;while(*value)aml_dsdt[aml_pos++]=static_cast<u8>(*value++);aml_dsdt[aml_pos++]=0;};
 for(u8 value=1;value<=9;++value) aml_integer(value);
 aml_string("Model");aml_string("Serial");aml_string("Li-ion");aml_string("Zenith");
 aml_dsdt[aml_pos++]=0x08;aml_dsdt[aml_pos++]='_';aml_dsdt[aml_pos++]='B';
 aml_dsdt[aml_pos++]='S';aml_dsdt[aml_pos++]='T';aml_dsdt[aml_pos++]=0x12;
 aml_dsdt[aml_pos++]=10;aml_dsdt[aml_pos++]=4;
 aml_integer(1);aml_integer(2);aml_integer(3);aml_integer(4);
 const u32 aml_length=aml_pos;
 aml_dsdt[4]=static_cast<u8>(aml_length);aml_dsdt[5]=static_cast<u8>(aml_length>>8);
 aml_dsdt[6]=static_cast<u8>(aml_length>>16);aml_dsdt[7]=static_cast<u8>(aml_length>>24);
 aml_dsdt[9]=static_cast<u8>(0U-power::acpi::checksum(aml_dsdt,aml_length));
 u64 thermal_tenths=0;
 ok&=expect(power::acpi::read_thermal_zone_temperature(aml_dsdt,aml_length,&thermal_tenths)==
            power::acpi::Status::Success&&thermal_tenths==3000,
            "ACPI AML constant _TMP thermal method evaluation");
 power::acpi::BatteryInfo battery_info{};
 ok&=expect(power::acpi::read_battery_info(aml_dsdt,aml_length,&battery_info)==
            power::acpi::Status::Success&&battery_info.design_capacity==2&&
            battery_info.model_number[0]=='M'&&battery_info.oem_info[0]=='Z',
            "ACPI AML constant _BIF battery information package");
 power::acpi::BatteryStatus battery_status{};
 ok&=expect(power::acpi::read_battery_status(aml_dsdt,aml_length,&battery_status)==
            power::acpi::Status::Success&&battery_status.state==1&&
            battery_status.remaining_capacity==3&&battery_status.present_voltage==4,
            "ACPI AML constant _BST battery status package");
 u8 aml_dynamic[160]{};for(u32 i=0;i<aml_length;++i)aml_dynamic[i]=aml_dsdt[i];
 aml_dynamic[43]=0x60;aml_dynamic[9]=0;
 aml_dynamic[9]=static_cast<u8>(0U-power::acpi::checksum(aml_dynamic,aml_length));
 ok&=expect(power::acpi::read_thermal_zone_temperature(aml_dynamic,aml_length,&thermal_tenths)==
            power::acpi::Status::Unsupported,
            "ACPI AML dynamic thermal method fails closed when interpreter opcode is unsupported");
 u8 aml_field_dsdt[256]{};aml_field_dsdt[0]='D';aml_field_dsdt[1]='S';aml_field_dsdt[2]='D';aml_field_dsdt[3]='T';
 u32 field_pos=36;
 const u8 op_region[]={0x5B,0x80,'R','E','G','0',3,0x0B,0x34,0x12,0x0A,0x20};
 for(u8 value:op_region) aml_field_dsdt[field_pos++]=value;
 const u8 field_op[]={0x5B,0x81,0x1F,'R','E','G','0',1,
     'T','E','M','P',16,'S','T','A','T',32,'R','A','T','E',32,
     'R','E','M','C',32,'V','O','L','T',32};
 for(u8 value:field_op) aml_field_dsdt[field_pos++]=value;
 const u8 thermal_method[]={0x14,0x11,'_','T','M','P',0,0x70,'T','E','M','P',0x60,0xA4,0x72,0x60,0x00,0x00};
 for(u8 value:thermal_method) aml_field_dsdt[field_pos++]=value;
 const u8 battery_method[]={0x14,0x1A,'_','B','S','T',0,0xA4,0x12,0x12,4,
     'S','T','A','T','R','A','T','E','R','E','M','C','V','O','L','T'};
 for(u8 value:battery_method) aml_field_dsdt[field_pos++]=value;
 aml_field_dsdt[4]=static_cast<u8>(field_pos);aml_field_dsdt[5]=static_cast<u8>(field_pos>>8);
 aml_field_dsdt[6]=static_cast<u8>(field_pos>>16);aml_field_dsdt[7]=static_cast<u8>(field_pos>>24);
 aml_field_dsdt[9]=static_cast<u8>(0U-power::acpi::checksum(aml_field_dsdt,field_pos));
 auto aml_region_read=[](void*,u8 space,u64 address,u8 bit_offset,u8 width,u64* value)->bool {
     if(space!=3||bit_offset||!value) return false;
     if(address==0x1234&&width==16) *value=3000;
     else if(address==0x1236&&width==32) *value=1;
     else if(address==0x123A&&width==32) *value=2;
     else if(address==0x123E&&width==32) *value=3;
     else if(address==0x1242&&width==32) *value=4;
     else return false;
     return true;
 };
 power::acpi::AmlIo aml_io{aml_region_read,nullptr};
 ok&=expect(power::acpi::read_thermal_zone_temperature_with_io(aml_field_dsdt,field_pos,&aml_io,&thermal_tenths)==
            power::acpi::Status::Success&&thermal_tenths==3000,
            "ACPI AML OperationRegion/Field dynamically reads thermal temperature");
 power::acpi::BatteryStatus dynamic_battery{};
 ok&=expect(power::acpi::read_battery_status_with_io(aml_field_dsdt,field_pos,&aml_io,&dynamic_battery)==
            power::acpi::Status::Success&&dynamic_battery.state==1&&dynamic_battery.present_rate==2&&
            dynamic_battery.remaining_capacity==3&&dynamic_battery.present_voltage==4,
            "ACPI AML dynamic _BST package reads four OperationRegion fields");
 u8 aml_bif_dsdt[256]{};aml_bif_dsdt[0]='D';aml_bif_dsdt[1]='S';aml_bif_dsdt[2]='D';aml_bif_dsdt[3]='T';
 u32 bif_pos=36;
 const u8 bif_region[]={0x5B,0x80,'B','R','E','G',3,0x0B,0x00,0x20,0x0A,0x30};
 for(u8 value:bif_region) aml_bif_dsdt[bif_pos++]=value;
 const u8 bif_field[]={0x5B,0x81,0x33,'B','R','E','G',1,
     'P','W','R','U',32,'D','C','A','P',32,'L','F','C','C',32,
     'T','E','C','H',32,'D','V','O','L',32,'W','C','A','P',32,
     'L','C','A','P',32,'G','R','A','N',32,'G','R','N','2',32};
 for(u8 value:bif_field) aml_bif_dsdt[bif_pos++]=value;
 const u8 bif_method_header[]={0x14,0x4D,0x04,'_','B','I','F',0,0xA4,0x12,0x43,0x04,13,
     'P','W','R','U','D','C','A','P','L','F','C','C','T','E','C','H','D','V','O','L',
     'W','C','A','P','L','C','A','P','G','R','A','N','G','R','N','2'};
 for(u8 value:bif_method_header) aml_bif_dsdt[bif_pos++]=value;
 auto bif_string=[&](const char* value){aml_bif_dsdt[bif_pos++]=0x0D;while(*value)aml_bif_dsdt[bif_pos++]=static_cast<u8>(*value++);aml_bif_dsdt[bif_pos++]=0;};
 bif_string("Model");bif_string("Serial");bif_string("Li-ion");bif_string("Zenith");
 aml_bif_dsdt[4]=static_cast<u8>(bif_pos);aml_bif_dsdt[5]=static_cast<u8>(bif_pos>>8);
 aml_bif_dsdt[6]=static_cast<u8>(bif_pos>>16);aml_bif_dsdt[7]=static_cast<u8>(bif_pos>>24);
 aml_bif_dsdt[9]=static_cast<u8>(0U-power::acpi::checksum(aml_bif_dsdt,bif_pos));
 auto bif_region_read=[](void*,u8 space,u64 address,u8 bit_offset,u8 width,u64* value)->bool {
     if(space!=3||bit_offset||width!=32||!value||address<0x2000||address>=0x2024||((address-0x2000)&3U)) return false;
     *value=((address-0x2000)/4U)+1U;return true;
 };
 power::acpi::AmlIo bif_io{bif_region_read,nullptr};
 power::acpi::BatteryInfo dynamic_info{};
 ok&=expect(power::acpi::read_battery_info_with_io(aml_bif_dsdt,bif_pos,&bif_io,&dynamic_info)==
            power::acpi::Status::Success&&dynamic_info.power_unit==1&&dynamic_info.design_capacity==2&&
            dynamic_info.last_full_charge_capacity==3&&dynamic_info.granularity2==9&&
            dynamic_info.model_number[0]=='M'&&dynamic_info.oem_info[0]=='Z',
            "ACPI AML dynamic _BIF package combines EC fields and string constants");
 u8 aml_malformed[160]{};for(u32 i=0;i<aml_length;++i)aml_malformed[i]=aml_dsdt[i];
 aml_malformed[bif_count_offset]=14;aml_malformed[9]=0;
 aml_malformed[9]=static_cast<u8>(0U-power::acpi::checksum(aml_malformed,aml_length));
 ok&=expect(power::acpi::read_battery_info(aml_malformed,aml_length,&battery_info)!=
            power::acpi::Status::Success,"ACPI AML malformed battery package rejection");
 u8 dsdt[49]{};dsdt[0]='D';dsdt[1]='S';dsdt[2]='D';dsdt[3]='T';dsdt[4]=49;
 dsdt[36]=0x08;dsdt[37]=0x5C;dsdt[38]='_';dsdt[39]='S';dsdt[40]='5';dsdt[41]='_';
 dsdt[42]=0x12;dsdt[43]=6;dsdt[44]=2;dsdt[45]=0x0A;dsdt[46]=5;dsdt[47]=0x0A;dsdt[48]=5;
 dsdt[9]=static_cast<u8>(0U-power::acpi::checksum(dsdt,sizeof(dsdt)));
 u8 sleep_a=0,sleep_b=0;
 ok&=expect(power::acpi::parse_s5_sleep_types(dsdt,sizeof(dsdt),&sleep_a,&sleep_b)==
     power::acpi::Status::Success&&sleep_a==5&&sleep_b==5,"ACPI AML _S5_ package parsing");
 dsdt[43]=3;dsdt[9]=0;dsdt[9]=static_cast<u8>(0U-power::acpi::checksum(dsdt,sizeof(dsdt)));
 ok&=expect(power::acpi::parse_s5_sleep_types(dsdt,sizeof(dsdt),&sleep_a,&sleep_b)!=
     power::acpi::Status::Success,"ACPI AML malformed _S5_ rejection");



 ok&=expect(smp::initialize()&&smp::add_cpu(0,0,true,true)&&smp::add_cpu(2,2,false,true)&&smp::validate(),"SMP topology discovery");
 ok&=expect(!smp::initialize(),"SMP topology rejects destructive reinitialization");
 zenith::smp::CpuInfo cpu_snapshot{};ok&=expect(smp::get_cpu(2,&cpu_snapshot)&&cpu_snapshot.apic_id==2&&cpu_snapshot.state==smp::CpuState::Discovered,"SMP topology returns a consistent CPU snapshot");
 ok&=expect(smp::online_count()==1&&smp::set_state(2,smp::CpuState::Starting)&&smp::set_state(2,smp::CpuState::Online)&&smp::online_count()==2&&smp::validate(),"SMP lifecycle");
 ok&=expect(!smp::set_state(2,smp::CpuState::Discovered),"SMP invalid transition rejection");
 std::puts(ok?"PASS: Phase 18 advanced resource foundations":"FAIL: Phase 18 advanced resource foundations");return ok?0:1;
}
