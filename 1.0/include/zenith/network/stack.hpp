#pragma once
#include <zenith/network/packet.hpp>
namespace zenith::network {
struct MacAddress { u8 bytes[6]; };
struct ArpIpv4Packet {
    u16 operation;
    MacAddress sender_mac;
    u32 sender_ipv4;
    MacAddress target_mac;
    u32 target_ipv4;
};
struct Icmpv4Message { u8 type; u8 code; u16 identifier; u16 sequence; const u8* payload; u64 payload_size; };
struct TcpSegment {
    u16 source_port;
    u16 destination_port;
    u32 sequence;
    u32 acknowledgement;
    u8 flags;
    u16 window;
    const u8* options;
    u16 options_size;
    const u8* payload;
    u64 payload_size;
};
struct TcpOptions {
    bool has_mss;
    u16 maximum_segment_size;
    bool has_window_scale;
    u8 window_scale;
    bool sack_permitted;
    u8 sack_block_count;
    u32 sack_left[4];
    u32 sack_right[4];
    bool has_timestamps;
    u32 timestamp_value;
    u32 timestamp_echo;
};
enum class StackStatus : u8 { Success, InvalidArgument, Truncated, Malformed, Unsupported, ChecksumError, BufferTooSmall };
StackStatus parse_arp_ipv4(const void* data, u64 size, ArpIpv4Packet* output);
StackStatus build_arp_ipv4(void* output, u64 capacity, u16 operation,
                           const MacAddress& sender_mac, u32 sender_ipv4,
                           const MacAddress& target_mac, u32 target_ipv4);
StackStatus parse_icmpv4(const void* data, u64 size, Icmpv4Message* output, bool verify_checksum = true);
StackStatus build_icmpv4_echo_reply(void* output, u64 capacity, const Icmpv4Message& request, u64* written);
StackStatus parse_tcp(const void* data, u64 size, TcpSegment* output);
StackStatus parse_tcp_options(const void* data, u64 size, TcpOptions* output);
bool verify_udp_ipv4_checksum(u32 source_ipv4, u32 destination_ipv4, const void* datagram, u64 size);
bool verify_tcp_ipv4_checksum(u32 source_ipv4, u32 destination_ipv4, const void* segment, u64 size);
bool verify_udp_ipv6_checksum(const u8 source_ipv6[16], const u8 destination_ipv6[16], const void* datagram, u64 size);
bool verify_tcp_ipv6_checksum(const u8 source_ipv6[16], const u8 destination_ipv6[16], const void* segment, u64 size);
bool verify_icmpv6_checksum(const u8 source_ipv6[16], const u8 destination_ipv6[16], const void* message, u64 size);
}
