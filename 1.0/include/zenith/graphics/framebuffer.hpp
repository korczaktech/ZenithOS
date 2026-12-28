#pragma once
#include <zenith/abi/boot_info.hpp>
#include <zenith/graphics/abi.hpp>
#include <zenith/types.hpp>

namespace zenith::graphics::framebuffer {
enum class Status : u8 {
    Success, NotInitialized, InvalidArgument, UnsupportedFormat,
    OutOfRange, PermissionDenied, CopyFailed
};
struct Statistics { u64 frames; u64 pixels; };
using PhysicalAddressResolver = void* (*)(u64 physical_address);

bool initialize(const ::zenith::abi::FramebufferInfo& info, PhysicalAddressResolver resolver);
bool is_initialized();
Status present(u64 process_id, const graphics::abi::FrameRequest& request);
Status query(graphics::abi::DisplayInfo& output);
Statistics statistics();
}
