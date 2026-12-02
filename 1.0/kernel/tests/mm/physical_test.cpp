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
        {0x00300000, 0x00100000, MemoryType::Reserved, 0, 0},
        {0x00100000, 0x00800000, MemoryType::Usable, 0, 0},
        {0x01000000, 0x00200000, MemoryType::Usable, 0, 0},
        {0x02000000, 0x00100000, MemoryType::Mmio, 0, 0},
        {0x1000000000ULL, 0x00200000, MemoryType::Usable, 0, 0}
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
    check(!is_managed(0x02000000), "never manages MMIO");
    check(!is_managed(0x1000000000ULL), "respects the 64 GiB physical-address ceiling");
    check(is_managed(0x00100000), "manages a complete usable frame");
    check(!is_managed(0x00100001), "rejects unaligned physical addresses");
    check(!is_allocated(0x00100000), "does not report free frames as allocated");

    const u64 first = allocate_frame();
    check(first != 0 && is_managed(first) && is_allocated(first), "allocates an eligible physical frame");
    check(statistics().free_frames == 2301, "decrements the free-frame count");
    check(!release(first, 1), "rejects a release with the wrong buddy order");
    check(free_frame(first), "releases an allocated frame");
    check(!is_allocated(first), "clears frame ownership after release");
    check(!free_frame(first), "rejects a double free");
    check(!free_frame(0x00300000), "rejects release of reserved memory");
    check(!free_frame(0x00100001), "rejects unaligned releases");
    check(!free_frame(0), "rejects physical address zero");
    check(allocate(kMaximumOrder + 1) == 0, "rejects an unsupported buddy order");
    check(statistics().free_frames == 2302, "restores the free-frame count");

    const u64 block = allocate(2);
    check(block != 0 && is_managed(block), "allocates a managed contiguous block");
    check((block & (4 * kPageSize - 1)) == 0,
          "aligns a multi-frame allocation to its block size");
    check(statistics().free_frames == 2298, "accounts for all frames in a block");
    check(!release(block, 1), "rejects an incorrect block order");
    check(release(block, 2), "releases a multi-frame block");
    check(!release(block, 2), "rejects a double release of a block");
    check(statistics().free_frames == 2302, "restores all frames after coalescing");

    const u64 large = allocate(4);
    check(large != 0 && (large & (16 * kPageSize - 1)) == 0,
          "allocates a naturally aligned 64 KiB block");
    check(release(large, 4), "releases the 64 KiB block");

    u64 held[2302]{};
    u64 held_count = 0;
    while (held_count < 2302) {
        const u64 address = allocate_frame();
        if (!address) break;
        held[held_count++] = address;
    }
    check(held_count == 2302, "allocates all eligible frames until exhaustion");
    check(statistics().free_frames == 0, "reports exhausted memory without underflow");
    check(allocate_frame() == 0, "fails cleanly after physical memory exhaustion");
    while (held_count) {
        --held_count;
        check(free_frame(held[held_count]), "releases frame after exhaustion");
    }
    check(statistics().free_frames == 2302, "restores the complete pool after stress release");

    BootInfo invalid = info;
    invalid.memory_map_entry_size = 1;
    check(!initialize(&invalid), "rejects an invalid descriptor size");
    check(statistics().free_frames == 0, "leaves allocator disabled after invalid input");

    MemoryMapEntry overflow_map[] = {
        {~0ULL - 0xFFFULL, 0x2000, MemoryType::Usable, 0, 0}
    };
    BootInfo overflow_info = info;
    overflow_info.memory_map_address = reinterpret_cast<u64>(overflow_map);
    overflow_info.memory_map_count = 1;
    check(!initialize(&overflow_info), "rejects physical memory descriptors with overflow");

    if (failures != 0) return 1;
    std::puts("PASS: physical buddy allocator tests");
    return 0;
}
