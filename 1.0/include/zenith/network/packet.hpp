#pragma once
#include <zenith/types.hpp>
namespace zenith::network {
enum class Status : u8 { Success, InvalidArgument, Truncated, Malformed, Unsupported, ChecksumError };
struct EthernetFrame { const u8* destination; const u8* source; u16 ether_type; const u8* payload; u64 payload_size; };
struct Ipv4Packet { u32 source; u32 destination; u16 identification; u8 protocol; const u8* payload; u64 payload_size; };
struct UdpDatagram { u16 source_port; u16 destination_port; const u8* payload; u64 payload_size; };
u16 checksum(const void* data, u64 size);
Status parse_ethernet(const void* data, u64 size, EthernetFrame* output);
Status parse_ipv4(const void* data, u64 size, bool verify_checksum, Ipv4Packet* output);
Status parse_udp(const void* data, u64 size, UdpDatagram* output);
}
