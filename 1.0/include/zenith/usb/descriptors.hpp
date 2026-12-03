#pragma once
#include <zenith/types.hpp>
namespace zenith::usb {
enum class Status : u8 { Success, InvalidArgument, Truncated, Malformed };
struct Descriptor { u8 length; u8 type; const u8* bytes; };
using DescriptorCallback = bool(*)(void*, const Descriptor&);
Status walk_descriptors(const void* data, u64 size, DescriptorCallback callback, void* context, u32* count);
Status validate_configuration(const void* data, u64 size, u32* descriptor_count, u32* interface_count, u32* endpoint_count);
}
