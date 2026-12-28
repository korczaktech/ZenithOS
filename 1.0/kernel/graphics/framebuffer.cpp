#include <zenith/graphics/framebuffer.hpp>
#include <zenith/process/process.hpp>

namespace zenith::graphics::framebuffer {
namespace {
volatile u32* target = nullptr;
u64 target_size = 0;
u32 target_width = 0;
u32 target_height = 0;
u32 target_stride = 0;
u32 target_format = 0;
bool ready = false;
u64 frame_count = 0;
u64 pixel_count = 0;
constexpr u64 kChunkPixels = 512;

bool add_overflow(u64 a, u64 b, u64& result) {
    result = a + b;
    return result < a;
}
}

bool initialize(const ::zenith::abi::FramebufferInfo& info, PhysicalAddressResolver resolver) {
    if (ready || !resolver || !info.physical_address || !info.size ||
        !info.width || !info.height || info.width > graphics::abi::kMaximumFrameDimension ||
        info.height > graphics::abi::kMaximumFrameDimension ||
        info.pixels_per_scanline < info.width || info.pixel_format > 1) return false;
    const u64 pixels = static_cast<u64>(info.pixels_per_scanline) * info.height;
    if (pixels > graphics::abi::kMaximumFrameBytes / sizeof(u32)) return false;
    const u64 bytes = pixels * sizeof(u32);
    u64 end = 0;
    if (bytes > info.size || add_overflow(info.physical_address, info.size, end) ||
        end > 0x100000000ULL) return false;
    auto* memory = static_cast<volatile u32*>(resolver(info.physical_address));
    if (!memory) return false;
    target = memory;
    target_size = info.size;
    target_width = info.width;
    target_height = info.height;
    target_stride = info.pixels_per_scanline;
    target_format = info.pixel_format;
    frame_count = 0;
    pixel_count = 0;
    ready = true;

    // Diagnostic grayscale bars: independent proof that GOP memory is writable.
    // The NML demo replaces this pattern when its first frame is presented.
    auto write_debug = [](const char* text) {
        while (*text) {
            const char value = *text++;
            asm volatile("outb %0,%1" :: "a"(value), "Nd"(static_cast<u16>(0x00E9)));
        }
    };
    write_debug("ZENITH_FRAMEBUFFER_WRITE_BEGIN\n");
    constexpr u32 shades[] = {
        0xFF202020U, 0xFF484848U, 0xFF707070U,
        0xFF989898U, 0xFFC0C0C0U, 0xFFFFFFFFU
    };
    for (u32 y = 0; y < target_height; ++y) {
        for (u32 x = 0; x < target_width; ++x) {
            const u32 band = (static_cast<u64>(x) * 6) / target_width;
            target[static_cast<u64>(y) * target_stride + x] = shades[band];
        }
    }
    write_debug("ZENITH_FRAMEBUFFER_WRITE_PASS\n");
    return true;
}

bool is_initialized() { return ready; }

Status present(u64 owner, const graphics::abi::FrameRequest& request) {
    if (!ready) return Status::NotInitialized;
    if (!owner || !request.pixels || request.size != sizeof(graphics::abi::FrameRequest) ||
        request.version != graphics::abi::kFrameRequestVersion ||
        !request.width || !request.height || request.width != target_width ||
        request.height != target_height || request.stride != target_stride ||
        request.pixel_format != target_format) return Status::InvalidArgument;
    const u64 expected = static_cast<u64>(request.stride) * request.height;
    if (expected != request.pixel_count ||
        expected > graphics::abi::kMaximumFrameBytes / sizeof(u32)) return Status::OutOfRange;
    const u64 target_bytes = expected * sizeof(u32);
    const u64 source_bytes = expected * sizeof(u64);
    if (target_bytes > target_size || request.pixels >= 0x0000800000000000ULL ||
        source_bytes > 0x0000800000000000ULL - request.pixels) return Status::OutOfRange;

    alignas(16) u64 chunk[kChunkPixels]{};
    u64 copied_pixels = 0;
    while (copied_pixels < expected) {
        const u64 count = (expected - copied_pixels) < kChunkPixels
            ? expected - copied_pixels : kChunkPixels;
        const u64 byte_offset = copied_pixels * sizeof(u64);
        const u64 chunk_bytes = count * sizeof(u64);
        if (!process::copy_from_user(owner, request.pixels + byte_offset,
                                     chunk, chunk_bytes)) return Status::PermissionDenied;
        for (u64 i = 0; i < count; ++i)
            target[copied_pixels + i] = static_cast<u32>(chunk[i]);
        copied_pixels += count;
    }
    ++frame_count;
    pixel_count += expected;
    return Status::Success;
}

Status query(graphics::abi::DisplayInfo& output) {
    if (!ready) return Status::NotInitialized;
    output = {sizeof(graphics::abi::DisplayInfo), graphics::abi::kDisplayInfoVersion,
              target_width, target_height, target_stride, target_format, 0};
    return Status::Success;
}

Statistics statistics() { return {frame_count, pixel_count}; }
}
