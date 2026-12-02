#include <zenith/mm/physical.hpp>

namespace zenith::mm::physical {
namespace {

constexpr u64 kFrameCount = kMaximumManagedAddress / kPageSize;
constexpr u64 kWordsPerBitmap = kFrameCount / 64;
constexpr u64 kMaximumMemoryMapEntries = 4096;
constexpr u64 kMaximumKernelSegments = 32;

alignas(64) u64 managed_bitmap[kWordsPerBitmap];
alignas(64) u64 allocated_bitmap[kWordsPerBitmap];

u64 managed_frames = 0;
u64 free_frames = 0;
u64 allocation_hint = 0;
bool initialized = false;

bool bit_is_set(const u64* bitmap, u64 index) {
    return (bitmap[index / 64] & (1ULL << (index % 64))) != 0;
}

void set_bit(u64* bitmap, u64 index) {
    bitmap[index / 64] |= 1ULL << (index % 64);
}

void clear_bit(u64* bitmap, u64 index) {
    bitmap[index / 64] &= ~(1ULL << (index % 64));
}

u64 minimum(u64 left, u64 right) {
    return left < right ? left : right;
}

bool add_overflow(u64 left, u64 right, u64& result) {
    result = left + right;
    return result < left;
}

// Excludes every frame touched by [base, base + length). This deliberately
// rounds outward so a partially covered page can never enter the allocator.
void exclude_range(u64 base, u64 length) {
    if (length == 0) return;
    u64 end = 0;
    if (add_overflow(base, length, end)) end = ~0ULL;
    if (base >= kMaximumManagedAddress) return;
    end = minimum(end, kMaximumManagedAddress);

    const u64 first = base / kPageSize;
    const u64 last = (end + (kPageSize - 1)) / kPageSize;
    for (u64 frame = first; frame < last; ++frame) {
        if (bit_is_set(managed_bitmap, frame)) {
            clear_bit(managed_bitmap, frame);
            --managed_frames;
        }
    }
}

void include_usable_range(u64 base, u64 length) {
    if (length == 0) return;
    u64 end = 0;
    if (add_overflow(base, length, end)) return;
    if (base >= kMaximumManagedAddress) return;
    end = minimum(end, kMaximumManagedAddress);

    // Only complete pages wholly contained in a usable descriptor are eligible.
    const u64 first = (base + (kPageSize - 1)) / kPageSize;
    const u64 last = end / kPageSize;
    for (u64 frame = first; frame < last; ++frame) {
        if (!bit_is_set(managed_bitmap, frame)) {
            set_bit(managed_bitmap, frame);
            ++managed_frames;
        }
    }
}

void clear_state() {
    for (u64 i = 0; i < kWordsPerBitmap; ++i) {
        managed_bitmap[i] = 0;
        allocated_bitmap[i] = 0;
    }
    managed_frames = 0;
    free_frames = 0;
    allocation_hint = 0;
    initialized = false;
}

}

bool initialize(const abi::BootInfo* boot_info) {
    clear_state();
    if (!boot_info ||
        boot_info->magic != abi::kBootInfoMagic ||
        boot_info->version_major != abi::kBootInfoMajor ||
        boot_info->header_size != sizeof(abi::BootInfo) ||
        boot_info->total_size < sizeof(abi::BootInfo) ||
        boot_info->memory_map_address == 0 ||
        boot_info->memory_map_count == 0 ||
        boot_info->memory_map_count > kMaximumMemoryMapEntries ||
        boot_info->memory_map_entry_size != sizeof(abi::MemoryMapEntry) ||
        boot_info->kernel_segment_count == 0 ||
        boot_info->kernel_segment_count > kMaximumKernelSegments ||
        boot_info->kernel_segments_address == 0) {
        return false;
    }

    const auto* entries = reinterpret_cast<const abi::MemoryMapEntry*>(
        boot_info->memory_map_address);
    const auto* segments = reinterpret_cast<const abi::KernelSegment*>(
        boot_info->kernel_segments_address);

    // Pass one admits only UEFI-conventional RAM.
    for (u64 i = 0; i < boot_info->memory_map_count; ++i) {
        const auto& entry = entries[i];
        u64 end = 0;
        if (entry.length == 0 ||
            add_overflow(entry.base, entry.length, end) ||
            static_cast<u32>(entry.type) > static_cast<u32>(abi::MemoryType::BadMemory)) {
            clear_state();
            return false;
        }
        if (entry.type == abi::MemoryType::Usable) {
            include_usable_range(entry.base, entry.length);
        }
    }

    // Pass two gives every non-usable descriptor precedence if firmware
    // descriptors overlap or are malformed. No reserved page can be freed.
    for (u64 i = 0; i < boot_info->memory_map_count; ++i) {
        const auto& entry = entries[i];
        if (entry.type != abi::MemoryType::Usable) {
            exclude_range(entry.base, entry.length);
        }
    }

    // Physical address zero and the legacy low-memory area are never allocated.
    exclude_range(0, 1024 * 1024);

    // Explicitly reserve all kernel backing pages even if a broken firmware map
    // classifies one of them as conventional memory.
    for (u32 i = 0; i < boot_info->kernel_segment_count; ++i) {
        const auto& segment = segments[i];
        if (segment.mapped_size == 0) {
            clear_state();
            return false;
        }
        exclude_range(segment.physical_address, segment.mapped_size);
    }

    // The BootInfo object and its arrays must remain reserved for the kernel.
    exclude_range(reinterpret_cast<u64>(boot_info), sizeof(abi::BootInfo));
    exclude_range(boot_info->memory_map_address,
                  boot_info->memory_map_count * sizeof(abi::MemoryMapEntry));
    exclude_range(boot_info->kernel_segments_address,
                  boot_info->kernel_segment_count * sizeof(abi::KernelSegment));

    free_frames = managed_frames;
    initialized = true;
    return true;
}

u64 allocate_frame() {
    if (!initialized || free_frames == 0) return 0;

    for (u64 offset = 0; offset < kFrameCount; ++offset) {
        const u64 index = (allocation_hint + offset) % kFrameCount;
        if (bit_is_set(managed_bitmap, index) &&
            !bit_is_set(allocated_bitmap, index)) {
            set_bit(allocated_bitmap, index);
            --free_frames;
            allocation_hint = (index + 1) % kFrameCount;
            return index * kPageSize;
        }
    }
    return 0;
}

bool free_frame(u64 physical_address) {
    if (!initialized || physical_address == 0 ||
        (physical_address & (kPageSize - 1)) != 0 ||
        physical_address >= kMaximumManagedAddress) {
        return false;
    }

    const u64 index = physical_address / kPageSize;
    if (!bit_is_set(managed_bitmap, index) ||
        !bit_is_set(allocated_bitmap, index)) {
        return false;
    }

    clear_bit(allocated_bitmap, index);
    ++free_frames;
    if (index < allocation_hint) allocation_hint = index;
    return true;
}

Statistics statistics() {
    return {
        kFrameCount,
        managed_frames,
        free_frames,
        managed_frames - free_frames,
        kMaximumManagedAddress
    };
}

bool is_managed(u64 physical_address) {
    if (!initialized || (physical_address & (kPageSize - 1)) != 0 ||
        physical_address >= kMaximumManagedAddress) {
        return false;
    }
    return bit_is_set(managed_bitmap, physical_address / kPageSize);
}

}
