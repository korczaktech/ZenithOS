#include <zenith/graphics/framebuffer.hpp>
#include <zenith/user/graphics.hpp>
#include <zenith/user/input.hpp>
#include <zenith/process/process.hpp>
#include <cstdio>
using namespace zenith;
namespace {
u32 framebuffer_pixels[4]{};
u32 failures = 0;
void check(bool value, const char* message) {
    if (!value) { std::fprintf(stderr, "FAIL: %s\n", message); ++failures; }
}
void* resolve(u64 address) {
    return address == 0xE0000000ULL ? framebuffer_pixels : nullptr;
}
extern "C" void syscall_test_set_process_id(u64 id);
}
int main() {
    abi::FramebufferInfo info{};
    info.physical_address = 0xE0000000ULL;
    info.size = sizeof(framebuffer_pixels);
    info.width = 2;
    info.height = 2;
    info.pixels_per_scanline = 2;
    info.pixel_format = 1;
    check(graphics::framebuffer::initialize(info, resolve), "initializes boot framebuffer");
    check(graphics::framebuffer::is_initialized(), "framebuffer becomes available");

    syscall_test_set_process_id(1);
    const u64 pixels[4] = {0xFF112233ULL, 0xFF445566ULL, 0xFF778899ULL, 0xFFAABBCCULL};
    check(process::copy_to_user(1, 0x2000, pixels, sizeof(pixels)),
          "copies user frame fixture");
    graphics::abi::FrameRequest request{
        sizeof(graphics::abi::FrameRequest), graphics::abi::kFrameRequestVersion,
        2, 2, 2, 1, 0x2000, 4
    };
    check(graphics::framebuffer::present(1, request) == graphics::framebuffer::Status::Success,
          "presents validated frame");
    for (u32 i = 0; i < 4; ++i)
        check(framebuffer_pixels[i] == static_cast<u32>(pixels[i]), "framebuffer receives exact pixel");
    auto stats = graphics::framebuffer::statistics();
    check(stats.frames == 1 && stats.pixels == 4, "records presentation statistics");

    request.width = 3;
    check(graphics::framebuffer::present(1, request) ==
          graphics::framebuffer::Status::InvalidArgument, "rejects mismatched dimensions");
    request.width = 2;
    request.pixels = 0x20000;
    check(graphics::framebuffer::present(1, request) ==
          graphics::framebuffer::Status::PermissionDenied, "rejects unowned user memory");
    request.pixels = 0x2000;
    request.pixel_count = 3;
    check(graphics::framebuffer::present(1, request) ==
          graphics::framebuffer::Status::OutOfRange, "rejects truncated pixel count");

    if (failures) {
        std::fprintf(stderr, "%u framebuffer test(s) failed\n", failures);
        return 1;
    }
    std::puts("PASS: Zenith framebuffer presentation tests");
    return 0;
}
