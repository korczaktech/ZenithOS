#include <zenith/mm/physical.hpp>

#include <cstdio>

using namespace zenith;
using namespace zenith::abi;
using namespace zenith::mm::physical;

namespace {
int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}
}

int main() {
    MemoryMapEntry map[] = {
        {0x00100000, 0x00800000, MemoryType::Usable, 0, 0},
        {0x00300000, 0x00100000, MemoryType::Reserved, 0, 0},
        {0x01000000, 0x00200000, MemoryType::Usable, 0, 0},
        {0x02000000, 0x00100000, MemoryType::Mmio, 0, 0}
    };
    KernelSegment segments[] = {
        {0xFFFFFFFF80000000ULL, 0x00500000, 0x00002000, 5, 4096}
    };
    BootInfo info{};
    info.magic = kBootInfoMagic;
    info.version_major = kBootInfoMajor;
    info.header_size = sizeof(BootInfo);
    info.total_size = sizeof(BootInfo);
    info.memory_map_address = reinterpret_cast<u64>(map);
    info.memory_map_count = sizeof(map) / sizeof(map[0]);
    info.memory_map_entry_size = sizeof(MemoryMapEntry);
    info.kernel_segments_address = reinterpret_cast<u64>(segments);
    info.kernel_segment_count = sizeof(segments) / sizeof(segments[0]);

    check(initialize(&info), "initializes from a valid UEFI map");
    auto stats = statistics();
    check(stats.total_frames == (64ULL * 1024 * 1024 * 1024) / 4096,
          "reports the configured physical frame limit");
    check(stats.managed_frames == 2302,
          "excludes reserved descriptors and kernel backing pages");
    check(stats.free_frames == 2302, "starts with all managed frames free");
    check(!is_managed(0), "never manages physical frame zero");
    check(!is_managed(0x00300000), "never manages reserved firmware memory");
    check(!is_managed(0x00500000), "never manages kernel backing memory");
    check(is_managed(0x00100000), "manages a complete usable frame");
    check(!is_managed(0x00100001), "rejects unaligned physical addresses");

    const u64 first = allocate_frame();
    check(first == 0x00100000, "allocates the first available physical frame");
    check(statistics().free_frames == 2301, "decrements the free-frame count");
    check(free_frame(first), "releases an allocated frame");
    check(!free_frame(first), "rejects a double free");
    check(!free_frame(0x00300000), "rejects release of reserved memory");
    check(!free_frame(0x00100001), "rejects unaligned releases");
    check(!free_frame(0), "rejects physical address zero");
    check(statistics().free_frames == 2302, "restores the free-frame count");

    const u64 second = allocate_frame();
    check(second == first, "reuses a released frame");
    check(free_frame(second), "releases a reused frame");

    BootInfo invalid = info;
    invalid.memory_map_entry_size = 1;
    check(!initialize(&invalid), "rejects an invalid descriptor size");
    check(statistics().free_frames == 0, "leaves allocator disabled after invalid input");

    if (failures != 0) return 1;
    std::puts("PASS: physical memory manager tests");
    return 0;
}
