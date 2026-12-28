#pragma once
#include <zenith/types.hpp>

namespace zenith::graphics::abi {
inline constexpr u32 kFrameRequestVersion = 1;
inline constexpr u32 kMaximumFrameDimension = 8192;
inline constexpr u64 kMaximumFrameBytes = 64ULL * 1024ULL * 1024ULL;

struct FrameRequest {
    u32 size;
    u32 version;
    u32 width;
    u32 height;
    u32 stride;
    u32 pixel_format;
    u64 pixels; // user pointer to u64 ARGB32 values; low 32 bits are consumed
    u64 pixel_count;
};
static_assert(sizeof(FrameRequest) == 40);

inline constexpr u32 kDisplayInfoVersion = 1;
struct DisplayInfo {
    u32 size;
    u32 version;
    u32 width;
    u32 height;
    u32 stride;
    u32 pixel_format;
    u64 reserved;
};
static_assert(sizeof(DisplayInfo) == 32);
}
