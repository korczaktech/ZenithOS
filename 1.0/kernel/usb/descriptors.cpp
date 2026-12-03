#include <zenith/usb/descriptors.hpp>
namespace zenith::usb {
Status walk_descriptors(const void* data, u64 size, DescriptorCallback cb, void* context, u32* count) {
    if (!data || !cb || !count) return Status::InvalidArgument;
    *count = 0; const auto* p = static_cast<const u8*>(data); u64 offset = 0;
    while (offset < size) {
        if (size - offset < 2) return Status::Truncated;
        const u8 length = p[offset], type = p[offset + 1];
        if (length < 2) return Status::Malformed;
        if (length > size - offset) return Status::Truncated;
        if (!cb(context, Descriptor{length, type, p + offset})) return Status::Malformed;
        ++*count; offset += length;
    }
    return Status::Success;
}
namespace {
struct Counts { u32 interfaces = 0, endpoints = 0; u8 expected_endpoints = 0, seen_endpoints = 0; bool has_interface = false; };
bool inspect(void* context, const Descriptor& d) {
    auto& c = *static_cast<Counts*>(context);
    if (d.type == 2) return d.length >= 9;
    if (d.type == 4) {
        if (d.length < 9) return false;
        if (c.has_interface && c.seen_endpoints != c.expected_endpoints) return false;
        ++c.interfaces; c.expected_endpoints = d.bytes[4]; c.seen_endpoints = 0; c.has_interface = true;
    } else if (d.type == 5) {
        if (d.length < 7 || !c.has_interface) return false;
        ++c.endpoints; ++c.seen_endpoints;
        if (c.seen_endpoints > c.expected_endpoints) return false;
    }
    return true;
}
}
Status validate_configuration(const void* data, u64 size, u32* descriptors, u32* interfaces, u32* endpoints) {
    if (!data || !descriptors || !interfaces || !endpoints) return Status::InvalidArgument;
    if (size < 9) return Status::Truncated;
    const auto* p = static_cast<const u8*>(data);
    if (p[0] < 9 || p[1] != 2) return Status::Malformed;
    const u16 total = static_cast<u16>(p[2] | (static_cast<u16>(p[3]) << 8));
    if (total < p[0]) return Status::Malformed;
    if (total > size) return Status::Truncated;
    Counts counts{};
    const Status status = walk_descriptors(data, total, inspect, &counts, descriptors);
    if (status != Status::Success) return status;
    if (!counts.has_interface || counts.seen_endpoints != counts.expected_endpoints || counts.interfaces != p[4])
        return Status::Malformed;
    *interfaces = counts.interfaces; *endpoints = counts.endpoints;
    return Status::Success;
}
}
