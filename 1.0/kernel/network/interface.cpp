#include <zenith/network/interface.hpp>
#include <zenith/network/packet.hpp>
#include <zenith/network/stack.hpp>
#include <zenith/drivers/network/e1000.hpp>

namespace zenith::network::interface {
namespace {
bool active = false;
u32 local_ipv4 = 0;
MacAddress local_mac{};
u16 ip_identification = 1;
Statistics counters{};

void put16(u8* p, u16 value) { p[0] = static_cast<u8>(value >> 8); p[1] = static_cast<u8>(value); }
void put32(u8* p, u32 value) {
    p[0] = static_cast<u8>(value >> 24); p[1] = static_cast<u8>(value >> 16);
    p[2] = static_cast<u8>(value >> 8); p[3] = static_cast<u8>(value);
}
bool same_mac(const u8* a, const MacAddress& b) {
    for (u32 i = 0; i < 6; ++i) if (a[i] != b.bytes[i]) return false;
    return true;
}
bool broadcast_mac(const u8* a) {
    for (u32 i = 0; i < 6; ++i) if (a[i] != 0xFF) return false;
    return true;
}
Status transmit_arp_reply(const EthernetFrame& ethernet, const ArpIpv4Packet& request) {
    u8 output[14 + 28]{};
    for (u32 i = 0; i < 6; ++i) { output[i] = request.sender_mac.bytes[i]; output[6 + i] = local_mac.bytes[i]; }
    put16(output + 12, 0x0806);
    if (build_arp_ipv4(output + 14, 28, 2, local_mac, local_ipv4,
                       request.sender_mac, request.sender_ipv4) != StackStatus::Success)
        return Status::DeviceError;
    (void)ethernet;
    const auto result = drivers::network::e1000::send(output, sizeof(output));
    if (result != drivers::network::e1000::Status::Success) return Status::DeviceError;
    ++counters.frames_sent;
    ++counters.arp_replies;
    return Status::Success;
}
Status transmit_icmp_reply(const EthernetFrame& ethernet, const Ipv4Packet& ip,
                           const Icmpv4Message& request) {
    u8 output[14 + 20 + 1500]{};
    for (u32 i = 0; i < 6; ++i) { output[i] = ethernet.source[i]; output[6 + i] = local_mac.bytes[i]; }
    put16(output + 12, 0x0800);
    u8* header = output + 14;
    u8* payload = header + 20;
    u64 icmp_size = 0;
    if (build_icmpv4_echo_reply(payload, 1500, request, &icmp_size) != StackStatus::Success ||
        icmp_size > 1480) return Status::DeviceError;
    header[0] = 0x45;
    put16(header + 2, static_cast<u16>(20 + icmp_size));
    put16(header + 4, ip_identification++);
    put16(header + 6, 0x4000);
    header[8] = 64;
    header[9] = 1;
    put32(header + 12, local_ipv4);
    put32(header + 16, ip.source);
    put16(header + 10, checksum(header, 20));
    const u16 frame_size = static_cast<u16>(14 + 20 + icmp_size);
    if (drivers::network::e1000::send(output, frame_size) != drivers::network::e1000::Status::Success)
        return Status::DeviceError;
    ++counters.frames_sent;
    ++counters.icmp_replies;
    return Status::Success;
}
Status handle_frame(const u8* bytes, u16 length) {
    EthernetFrame ethernet{};
    if (parse_ethernet(bytes, length, &ethernet) != zenith::network::Status::Success) {
        ++counters.frames_dropped; return Status::Unsupported;
    }
    if (ethernet.ether_type == 0x0806) {
        ArpIpv4Packet arp{};
        if (parse_arp_ipv4(ethernet.payload, ethernet.payload_size, &arp) != StackStatus::Success ||
            arp.operation != 1 || arp.target_ipv4 != local_ipv4 ||
            (!same_mac(ethernet.destination, local_mac) && !broadcast_mac(ethernet.destination))) {
            ++counters.frames_dropped; return Status::Unsupported;
        }
        return transmit_arp_reply(ethernet, arp);
    }
    if (ethernet.ether_type == 0x0800) {
        Ipv4Packet ip{};
        if (parse_ipv4(ethernet.payload, ethernet.payload_size, true, &ip) != zenith::network::Status::Success ||
            ip.destination != local_ipv4 || ip.protocol != 1) {
            ++counters.frames_dropped; return Status::Unsupported;
        }
        Icmpv4Message icmp{};
        if (parse_icmpv4(ip.payload, ip.payload_size, &icmp) != StackStatus::Success ||
            icmp.type != 8 || icmp.code != 0) {
            ++counters.frames_dropped; return Status::Unsupported;
        }
        return transmit_icmp_reply(ethernet, ip, icmp);
    }
    ++counters.frames_dropped;
    return Status::Unsupported;
}
}

bool initialize(u32 ipv4) {
    if (active || !ipv4 || !drivers::network::e1000::ready()) return false;
    u8 address[6]{};
    if (!drivers::network::e1000::mac_address(address)) return false;
    for (u32 i = 0; i < 6; ++i) local_mac.bytes[i] = address[i];
    local_ipv4 = ipv4;
    counters = {};
    active = true;
    return true;
}
bool ready() { return active; }
u32 ipv4_address() { return local_ipv4; }
MacAddress mac_address() { return local_mac; }
Statistics statistics() { return counters; }
Status poll(u32 budget, u32* processed) {
    if (!active) return Status::NotInitialized;
    if (!processed || !budget) return Status::InvalidArgument;
    *processed = 0;
    u8 frame[2048]{};
    while (*processed < budget) {
        u16 length = 0;
        const auto result = drivers::network::e1000::receive(frame, sizeof(frame), &length);
        if (result == drivers::network::e1000::Status::Busy) break;
        if (result != drivers::network::e1000::Status::Success) {
            ++counters.frames_dropped;
            if (result == drivers::network::e1000::Status::NotInitialized) return Status::DeviceError;
            continue;
        }
        ++*processed;
        ++counters.frames_received;
        (void)handle_frame(frame, length);
    }
    return *processed ? Status::Success : Status::NoFrame;
}
}
