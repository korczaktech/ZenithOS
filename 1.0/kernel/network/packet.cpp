#include <zenith/network/packet.hpp>
namespace zenith::network {
namespace {
u16 be16(const u8* p) { return static_cast<u16>((static_cast<u16>(p[0]) << 8) | p[1]); }
u32 be32(const u8* p) { return (static_cast<u32>(p[0]) << 24) | (static_cast<u32>(p[1]) << 16) | (static_cast<u32>(p[2]) << 8) | p[3]; }
}
u16 checksum(const void* data, u64 size) {
    if (!data) return 0;
    const auto* p = static_cast<const u8*>(data);
    u32 sum = 0;
    while (size >= 2) { sum += be16(p); p += 2; size -= 2; }
    if (size) sum += static_cast<u32>(p[0]) << 8;
    while (sum >> 16) sum = (sum & 0xFFFFU) + (sum >> 16);
    return static_cast<u16>(~sum);
}
Status parse_ethernet(const void* data, u64 size, EthernetFrame* out) {
    if (!data || !out) return Status::InvalidArgument;
    if (size < 14) return Status::Truncated;
    const auto* p = static_cast<const u8*>(data);
    *out = {p, p + 6, be16(p + 12), p + 14, size - 14};
    if (out->ether_type == 0x8100 || out->ether_type == 0x88A8) {
        if (size < 18) return Status::Truncated;
        out->ether_type = be16(p + 16);
        out->payload = p + 18;
        out->payload_size = size - 18;
    }
    return Status::Success;
}
Status parse_ipv4(const void* data, u64 size, bool verify, Ipv4Packet* out) {
    if (!data || !out) return Status::InvalidArgument;
    if (size < 20) return Status::Truncated;
    const auto* p = static_cast<const u8*>(data);
    if ((p[0] >> 4) != 4) return Status::Malformed;
    const u64 header_size = static_cast<u64>(p[0] & 0x0F) * 4;
    if (header_size < 20 || header_size > size) return Status::Malformed;
    const u16 total = be16(p + 2);
    if (total < header_size) return Status::Malformed;
    if (total > size) return Status::Truncated;
    if (verify && checksum(p, header_size) != 0) return Status::ChecksumError;
    const u16 fragment = be16(p + 6);
    if ((fragment & 0x3FFFU) != 0) return Status::Unsupported;
    *out = {be32(p + 12), be32(p + 16), be16(p + 4), p[9], p + header_size, total - header_size};
    return Status::Success;
}
Status parse_udp(const void* data, u64 size, UdpDatagram* out) {
    if (!data || !out) return Status::InvalidArgument;
    if (size < 8) return Status::Truncated;
    const auto* p = static_cast<const u8*>(data);
    const u16 length = be16(p + 4);
    if (length < 8) return Status::Malformed;
    if (length > size) return Status::Truncated;
    *out = {be16(p), be16(p + 2), p + 8, static_cast<u64>(length - 8)};
    return Status::Success;
}
}
