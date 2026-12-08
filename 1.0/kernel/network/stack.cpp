#include <zenith/network/stack.hpp>
namespace zenith::network {
namespace {
u16 read_be16(const u8* p) { return static_cast<u16>((static_cast<u16>(p[0]) << 8) | p[1]); }
u32 read_be32(const u8* p) { return (static_cast<u32>(p[0]) << 24) | (static_cast<u32>(p[1]) << 16) | (static_cast<u32>(p[2]) << 8) | p[3]; }
void write_be16(u8* p, u16 v) { p[0] = static_cast<u8>(v >> 8); p[1] = static_cast<u8>(v); }
void write_be32(u8* p, u32 v) { p[0] = static_cast<u8>(v >> 24); p[1] = static_cast<u8>(v >> 16); p[2] = static_cast<u8>(v >> 8); p[3] = static_cast<u8>(v); }
u32 checksum_sum(const u8* p, u64 size, u32 sum = 0) {
    while (size >= 2) { sum += read_be16(p); p += 2; size -= 2; }
    if (size) sum += static_cast<u32>(p[0]) << 8;
    while (sum >> 16) sum = (sum & 0xFFFFU) + (sum >> 16);
    return sum;
}
}
StackStatus parse_arp_ipv4(const void* data, u64 size, ArpIpv4Packet* out) {
    if (!data || !out) return StackStatus::InvalidArgument;
    if (size < 28) return StackStatus::Truncated;
    const auto* p = static_cast<const u8*>(data);
    if (read_be16(p) != 1 || read_be16(p + 2) != 0x0800 || p[4] != 6 || p[5] != 4)
        return StackStatus::Unsupported;
    const u16 operation = read_be16(p + 6);
    if (operation != 1 && operation != 2) return StackStatus::Unsupported;
    ArpIpv4Packet value{};
    value.operation = operation;
    for (u32 i = 0; i < 6; ++i) { value.sender_mac.bytes[i] = p[8 + i]; value.target_mac.bytes[i] = p[18 + i]; }
    value.sender_ipv4 = read_be32(p + 14);
    value.target_ipv4 = read_be32(p + 24);
    *out = value;
    return StackStatus::Success;
}
StackStatus build_arp_ipv4(void* output, u64 capacity, u16 operation,
                           const MacAddress& sender_mac, u32 sender_ipv4,
                           const MacAddress& target_mac, u32 target_ipv4) {
    if (!output) return StackStatus::InvalidArgument;
    if (operation != 1 && operation != 2) return StackStatus::Unsupported;
    if (capacity < 28) return StackStatus::BufferTooSmall;
    auto* p = static_cast<u8*>(output);
    for (u32 i = 0; i < 28; ++i) p[i] = 0;
    write_be16(p, 1); write_be16(p + 2, 0x0800); p[4] = 6; p[5] = 4; write_be16(p + 6, operation);
    for (u32 i = 0; i < 6; ++i) { p[8 + i] = sender_mac.bytes[i]; p[18 + i] = target_mac.bytes[i]; }
    write_be32(p + 14, sender_ipv4); write_be32(p + 24, target_ipv4);
    return StackStatus::Success;
}
StackStatus parse_icmpv4(const void* data, u64 size, Icmpv4Message* out, bool verify) {
    if (!data || !out) return StackStatus::InvalidArgument;
    if (size < 8) return StackStatus::Truncated;
    const auto* p = static_cast<const u8*>(data);
    if (verify && checksum(p, size) != 0) return StackStatus::ChecksumError;
    const u8 type = p[0], code = p[1];
    if ((type == 0 || type == 8) && code != 0) return StackStatus::Malformed;
    if (type != 0 && type != 8 && type != 3 && type != 11) return StackStatus::Unsupported;
    *out = {type, code, read_be16(p + 4), read_be16(p + 6), p + 8, size - 8};
    return StackStatus::Success;
}
StackStatus build_icmpv4_echo_reply(void* output, u64 capacity, const Icmpv4Message& request, u64* written) {
    if (!output || !written || (!request.payload && request.payload_size)) return StackStatus::InvalidArgument;
    *written = 0;
    if (request.type != 8 || request.code != 0) return StackStatus::Unsupported;
    if (request.payload_size > static_cast<u64>(~static_cast<u64>(0)) - 8) return StackStatus::Malformed;
    const u64 required = 8 + request.payload_size;
    if (capacity < required) return StackStatus::BufferTooSmall;
    auto* p = static_cast<u8*>(output);
    p[0] = 0; p[1] = 0; p[2] = p[3] = 0;
    write_be16(p + 4, request.identifier); write_be16(p + 6, request.sequence);
    for (u64 i = 0; i < request.payload_size; ++i) p[8 + i] = request.payload[i];
    write_be16(p + 2, checksum(p, required));
    *written = required;
    return StackStatus::Success;
}
StackStatus parse_tcp(const void* data, u64 size, TcpSegment* out) {
    if (!data || !out) return StackStatus::InvalidArgument;
    if (size < 20) return StackStatus::Truncated;
    const auto* p = static_cast<const u8*>(data);
    const u64 header_size = static_cast<u64>(p[12] >> 4) * 4;
    if (header_size < 20) return StackStatus::Malformed;
    if (header_size > size) return StackStatus::Truncated;
    const u16 options_size=static_cast<u16>(header_size-20);
    *out = {read_be16(p), read_be16(p + 2), read_be32(p + 4), read_be32(p + 8),
            static_cast<u8>(p[13]), read_be16(p + 14), options_size?p+20:nullptr,
            options_size,p + header_size, size - header_size};
    return StackStatus::Success;
}

StackStatus parse_tcp_options(const void* data,u64 size,TcpOptions* out) {
    if(!out||(!data&&size)) return StackStatus::InvalidArgument;
    if(size>40||size%4) return StackStatus::Malformed;
    *out={};
    const auto* bytes=static_cast<const u8*>(data);
    u64 offset=0;
    while(offset<size) {
        const u8 kind=bytes[offset];
        if(kind==0) break;
        if(kind==1) { ++offset; continue; }
        if(size-offset<2) return StackStatus::Truncated;
        const u8 length=bytes[offset+1];
        if(length<2) return StackStatus::Malformed;
        if(length>size-offset) return StackStatus::Truncated;
        const u8* option=bytes+offset;
        switch(kind) {
            case 2:
                if(length!=4||out->has_mss) return StackStatus::Malformed;
                out->has_mss=true;
                out->maximum_segment_size=read_be16(option+2);
                if(!out->maximum_segment_size) return StackStatus::Malformed;
                break;
            case 3:
                if(length!=3||out->has_window_scale||option[2]>14) return StackStatus::Malformed;
                out->has_window_scale=true;
                out->window_scale=option[2];
                break;
            case 4:
                if(length!=2||out->sack_permitted) return StackStatus::Malformed;
                out->sack_permitted=true;
                break;
            case 5:
                if(out->sack_block_count||length<10||((length-2)%8)!=0||
                   (length-2)/8>4) return StackStatus::Malformed;
                out->sack_block_count=static_cast<u8>((length-2)/8);
                for(u8 block=0;block<out->sack_block_count;++block) {
                    const u8* pair=option+2+static_cast<u32>(block)*8;
                    out->sack_left[block]=read_be32(pair);
                    out->sack_right[block]=read_be32(pair+4);
                    if(static_cast<i32>(out->sack_right[block]-out->sack_left[block])<=0)
                        return StackStatus::Malformed;
                }
                break;
            case 8:
                if(length!=10||out->has_timestamps) return StackStatus::Malformed;
                out->has_timestamps=true;
                out->timestamp_value=read_be32(option+2);
                out->timestamp_echo=read_be32(option+6);
                break;
            default:
                break;
        }
        offset+=length;
    }
    return StackStatus::Success;
}

bool verify_tcp_ipv4_checksum(u32 source,u32 destination,const void* segment,u64 size) {
    if(!segment||size<20||size>0xFFFFU) return false;
    const auto* bytes=static_cast<const u8*>(segment);
    const u64 header_size=static_cast<u64>(bytes[12]>>4)*4U;
    if(header_size<20||header_size>size) return false;
    u32 sum=0;
    sum+=(source>>16)&0xFFFFU; sum+=source&0xFFFFU;
    sum+=(destination>>16)&0xFFFFU; sum+=destination&0xFFFFU;
    sum+=6U; sum+=static_cast<u32>(size);
    return checksum_sum(bytes,size,sum)==0xFFFFU;
}
bool verify_udp_ipv4_checksum(u32 source, u32 destination, const void* datagram, u64 size) {
    if (!datagram || size < 8 || size > 0xFFFFU) return false;
    const auto* p = static_cast<const u8*>(datagram);
    const u16 length = read_be16(p + 4);
    if (length < 8 || length != size) return false;
    if (read_be16(p + 6) == 0) return true;
    u32 sum = 0;
    sum += (source >> 16) & 0xFFFFU; sum += source & 0xFFFFU;
    sum += (destination >> 16) & 0xFFFFU; sum += destination & 0xFFFFU;
    sum += 17; sum += static_cast<u32>(length);
    sum = checksum_sum(p, size, sum);
    return sum == 0xFFFFU;
}
namespace {
bool verify_ipv6_transport_checksum(const u8 source[16],const u8 destination[16],
                                   const void* segment,u64 size,u8 protocol) {
    if(!source||!destination||!segment||!size||size>0xFFFFFFFFULL) return false;
    u8 pseudo[40]{};
    for(u32 i=0;i<16;++i) { pseudo[i]=source[i]; pseudo[16+i]=destination[i]; }
    const u32 length=static_cast<u32>(size);
    pseudo[32]=static_cast<u8>(length>>24);
    pseudo[33]=static_cast<u8>(length>>16);
    pseudo[34]=static_cast<u8>(length>>8);
    pseudo[35]=static_cast<u8>(length);
    pseudo[39]=protocol;
    return checksum_sum(static_cast<const u8*>(segment),size,checksum_sum(pseudo,sizeof(pseudo)))==0xFFFFU;
}
}
bool verify_udp_ipv6_checksum(const u8 source[16],const u8 destination[16],
                              const void* datagram,u64 size) {
    if(!datagram||size<8||size>0xFFFFU) return false;
    const auto* bytes=static_cast<const u8*>(datagram);
    const u16 length=read_be16(bytes+4);
    if(length<8||length!=size||read_be16(bytes+6)==0) return false;
    return verify_ipv6_transport_checksum(source,destination,datagram,size,17);
}
bool verify_tcp_ipv6_checksum(const u8 source[16],const u8 destination[16],
                              const void* segment,u64 size) {
    if(!segment||size<20||size>0xFFFFFFFFULL) return false;
    const auto* bytes=static_cast<const u8*>(segment);
    const u64 header_size=static_cast<u64>(bytes[12]>>4)*4U;
    if(header_size<20||header_size>size) return false;
    return verify_ipv6_transport_checksum(source,destination,segment,size,6);
}
bool verify_icmpv6_checksum(const u8 source[16],const u8 destination[16],
                            const void* message,u64 size) {
    return verify_ipv6_transport_checksum(source,destination,message,size,58);
}


}
