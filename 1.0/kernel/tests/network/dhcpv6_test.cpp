#include <zenith/network/dhcpv6.hpp>
#include <cstdio>
using namespace zenith;
using namespace zenith::network::dhcpv6;
int main() {
    bool ok=true;
    auto check=[&](bool value,const char* name){if(!value){std::printf("FAIL: %s\n",name);ok=false;}};
    const u8 duid[]={0,3,0,1,0x52,0x54,0,0x12,0x34,0x56};
    Option options[]={{1,duid,sizeof(duid)}};
    u8 packet[64]{};u32 written=0;
    check(build_message(1,0x123456,options,1,packet,sizeof(packet),&written)==Status::Success,"build SOLICIT");
    Message message{};
    check(parse(packet,written,&message)==Status::Success&&message.type==1&&message.transaction_id==0x123456,"parse message");
    Option found{};
    check(find_option(message,1,&found)==Status::Success&&validate_client_id(found)==Status::Success,"client DUID-LL");
    check(find_option(message,2,&found)==Status::NotFound,"missing server ID");
    check(parse(packet,3,&message)==Status::Truncated,"truncated header");
    u8 malformed[]={1,0,0,1,0,1,0,8,1,2};
    check(parse(malformed,sizeof(malformed),&message)==Status::Truncated,"truncated option payload");
    u8 malformed_duid[]={0,3,0,1};
    Option bad{1,malformed_duid,sizeof(malformed_duid)};
    check(validate_client_id(bad)==Status::Malformed,"short DUID");
    u32 untouched=99;
    check(build_message(1,1,options,1,packet,4,&untouched)==Status::BufferTooSmall&&untouched==99,"capacity failure is non-mutating");
    std::puts(ok?"PASS: DHCPv6 codec":"FAIL: DHCPv6 codec");
    return ok?0:1;
}