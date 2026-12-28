#pragma once
#include <zenith/graphics/abi.hpp>
#include <zenith/user/syscall.hpp>

namespace zenith::user::graphics {
inline i64 query(zenith::graphics::abi::DisplayInfo& output) {
    const u64 result = invoke(Syscall::GraphicsGetInfo,
        reinterpret_cast<u64>(&output));
    return static_cast<i64>(result);
}
inline i64 present(const zenith::graphics::abi::FrameRequest& request) {
    const u64 result = invoke(Syscall::GraphicsPresent,
        reinterpret_cast<u64>(&request));
    return static_cast<i64>(result);
}
}
