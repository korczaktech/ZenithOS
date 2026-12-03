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
Status parse_ipv6(const void* data, u64 size, Ipv6Packet* out) {
    if (!data || !out) return Status::InvalidArgument;
    if (size < 40) return Status::Truncated;
    const auto* p = static_cast<const u8*>(data);
    if ((p[0] >> 4) != 6) return Status::Malformed;
    const u16 payload_length = be16(p + 4);
    if (static_cast<u64>(payload_length) > size - 40) return Status::Truncated;

    Ipv6Packet value{};
    value.traffic_class = static_cast<u8>(((p[0] & 0x0FU) << 4) | (p[1] >> 4));
    value.flow_label = (static_cast<u32>(p[1] & 0x0FU) << 16) |
                       (static_cast<u32>(p[2]) << 8) | p[3];
    for (u32 i = 0; i < 16; ++i) {
        value.source[i] = p[8 + i];
        value.destination[i] = p[24 + i];
    }
    value.hop_limit = p[7];

    u8 next = p[6];
    u64 offset = 40;
    const u64 end = 40 + payload_length;
    // Bound extension-header traversal to prevent malicious chains from
    // consuming unbounded CPU time.
    for (u32 extensions = 0; extensions < 8; ++extensions) {
        if (next == 0 || next == 43 || next == 60 || next == 135 || next == 139 || next == 140) {
            if (end - offset < 2) return Status::Truncated;
            const u8* header = p + offset;
            const u64 length = (static_cast<u64>(header[1]) + 1) * 8;
            if (length > end - offset) return Status::Truncated;
            next = header[0];
            offset += length;
            continue;
        }
        if (next == 51) {
            if (end - offset < 2) return Status::Truncated;
            const u8* header = p + offset;
            const u64 length = (static_cast<u64>(header[1]) + 2) * 4;
            if (length < 8 || length > end - offset) return Status::Truncated;
            next = header[0];
            offset += length;
            continue;
        }
        if (next == 44) {
            if (end - offset < 8) return Status::Truncated;
            const u8* header = p + offset;
            const u16 fragment = be16(header + 2);
            // Reassembly is deliberately not attempted here. Atomic fragments
            // are safe to skip; fragmented datagrams must be handled upstream.
            if ((fragment & 0xFFF9U) != 0) return Status::Unsupported;
            next = header[0];
            offset += 8;
            continue;
        }
        break;
    }
    if (next == 0 || next == 43 || next == 44 || next == 51 ||
        next == 60 || next == 135 || next == 139 || next == 140)
        return Status::Unsupported; // More than eight extension headers.
    value.next_header = next;
    value.payload = p + offset;
    value.payload_size = end - offset;
    *out = value;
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
