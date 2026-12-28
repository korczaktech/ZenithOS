#include <zenith/mm/physical.hpp>
#include <zenith/kernel/spinlock.hpp>

namespace zenith::mm::physical {
namespace {

constexpr u64 kFrameCount = kMaximumManagedAddress / kPageSize;
constexpr u64 kManagedWords = kFrameCount / 64;
constexpr u64 kFreeBitmapBits = 2 * kFrameCount - 1;
constexpr u64 kFreeBitmapWords = (kFreeBitmapBits + 63) / 64;
constexpr u64 kMaximumMemoryMapEntries = 4096;
constexpr u64 kMaximumKernelSegments = 32;
constexpr u8 kNotAllocated = 0xFF;
constexpr u8 kAllocatedInterior = 0xFE;

alignas(64) u64 managed_bitmap[kManagedWords];
alignas(64) u64 free_bitmap[kFreeBitmapWords];
alignas(64) u8 allocated_order[kFrameCount];

u64 free_hint[kMaximumOrder + 1];
u64 managed_frames = 0;
u64 free_frames = 0;
bool initialized = false;
zenith::kernel::synchronization::Spinlock pmm_lock;

constexpr u64 block_count(u8 order) {
    return kFrameCount >> order;
}

constexpr u64 bitmap_offset(u8 order) {
    u64 offset = 0;
    for (u8 i = 0; i < order; ++i) offset += block_count(i);
    return offset;
}

bool bit_is_set(const u64* bitmap, u64 bit) {
    return (bitmap[bit / 64] & (1ULL << (bit % 64))) != 0;
}

void set_bit(u64* bitmap, u64 bit) {
    bitmap[bit / 64] |= 1ULL << (bit % 64);
}

void clear_bit(u64* bitmap, u64 bit) {
    bitmap[bit / 64] &= ~(1ULL << (bit % 64));
}

bool managed(u64 frame) {
    return bit_is_set(managed_bitmap, frame);
}

bool free_block(u8 order, u64 index) {
    return bit_is_set(free_bitmap, bitmap_offset(order) + index);
}

void set_free_block(u8 order, u64 index) {
    set_bit(free_bitmap, bitmap_offset(order) + index);
    if (index < free_hint[order]) free_hint[order] = index;
}

void clear_free_block(u8 order, u64 index) {
    clear_bit(free_bitmap, bitmap_offset(order) + index);
}

bool add_overflow(u64 left, u64 right, u64& result) {
    result = left + right;
    return result < left;
}

u64 minimum(u64 left, u64 right) {
    return left < right ? left : right;
}

void exclude_range(u64 base, u64 length) {
    if (length == 0 || base >= kMaximumManagedAddress) return;
    u64 end = 0;
    if (add_overflow(base, length, end)) end = ~0ULL;
    end = minimum(end, kMaximumManagedAddress);

    const u64 first = base / kPageSize;
    const u64 last = (end + kPageSize - 1) / kPageSize;
    for (u64 frame = first; frame < last; ++frame) {
        if (managed(frame)) {
            clear_bit(managed_bitmap, frame);
            --managed_frames;
        }
    }
}

void include_usable_range(u64 base, u64 length) {
    if (length == 0 || base >= kMaximumManagedAddress) return;
    u64 end = 0;
    if (add_overflow(base, length, end)) return;
    end = minimum(end, kMaximumManagedAddress);

    const u64 first = (base + kPageSize - 1) / kPageSize;
    const u64 last = end / kPageSize;
    for (u64 frame = first; frame < last; ++frame) {
        if (!managed(frame)) {
            set_bit(managed_bitmap, frame);
            ++managed_frames;
        }
    }
}

bool range_is_managed(u64 first, u64 count) {
    for (u64 i = 0; i < count; ++i) {
        if (!managed(first + i)) return false;
    }
    return true;
}

void clear_state() {
    for (u64 i = 0; i < kManagedWords; ++i) managed_bitmap[i] = 0;
    for (u64 i = 0; i < kFreeBitmapWords; ++i) free_bitmap[i] = 0;
    for (u64 i = 0; i < kFrameCount; ++i) allocated_order[i] = kNotAllocated;
    for (u8 i = 0; i <= kMaximumOrder; ++i) free_hint[i] = block_count(i);
    managed_frames = 0;
    free_frames = 0;
    initialized = false;
}

void build_free_blocks() {
    u64 frame = 0;
    while (frame < kFrameCount) {
        if (!managed(frame)) {
            ++frame;
            continue;
        }

        u8 order = kMaximumOrder;
        while (order > 0) {
            const u64 count = 1ULL << order;
            if ((frame & (count - 1)) == 0 &&
                frame + count <= kFrameCount &&
                range_is_managed(frame, count)) {
                break;
            }
            --order;
        }

        set_free_block(order, frame >> order);
        frame += 1ULL << order;
    }
    free_frames = managed_frames;
}

bool find_free_block_range(u8 order, u64 begin, u64 end, u64& index) {
    if (begin >= end) return false;
    const u64 offset = bitmap_offset(order);
    const u64 first_bit = offset + begin;
    const u64 end_bit = offset + end;
    const u64 first_word = first_bit / 64;
    const u64 last_word = (end_bit - 1) / 64;

    for (u64 word = first_word; word <= last_word; ++word) {
        u64 candidates = free_bitmap[word];
        if (word == first_word)
            candidates &= ~0ULL << (first_bit % 64);
        if (word == last_word && (end_bit % 64) != 0)
            candidates &= (1ULL << (end_bit % 64)) - 1;
        if (candidates) {
            const u64 bit = word * 64 + static_cast<u64>(__builtin_ctzll(candidates));
            index = bit - offset;
            return true;
        }
    }
    return false;
}

bool find_free_block(u8 order, u64& index) {
    const u64 count = block_count(order);
    const u64 start = free_hint[order] < count ? free_hint[order] : 0;
    return find_free_block_range(order, start, count, index) ||
           find_free_block_range(order, 0, start, index);
}

}

bool initialize(const abi::BootInfo* boot_info) {
    zenith::kernel::synchronization::LockGuard guard(pmm_lock);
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

    // Validate span arithmetic before dereferencing firmware-provided pointers.
    u64 map_bytes = boot_info->memory_map_count * sizeof(abi::MemoryMapEntry);
    u64 map_end = 0;
    u64 segment_bytes = static_cast<u64>(boot_info->kernel_segment_count) * sizeof(abi::KernelSegment);
    u64 segment_end = 0;
    u64 boot_info_end = 0;
    if (add_overflow(boot_info->memory_map_address, map_bytes, map_end) ||
        add_overflow(boot_info->kernel_segments_address, segment_bytes, segment_end) ||
        add_overflow(reinterpret_cast<u64>(boot_info), sizeof(abi::BootInfo), boot_info_end)) {
        return false;
    }

    const auto* entries = reinterpret_cast<const abi::MemoryMapEntry*>(
        boot_info->memory_map_address);
    const auto* segments = reinterpret_cast<const abi::KernelSegment*>(
        boot_info->kernel_segments_address);

    // First admit only UEFI-conventional RAM.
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

    // Reserved descriptors win over usable descriptors in any overlap.
    for (u64 i = 0; i < boot_info->memory_map_count; ++i) {
        const auto& entry = entries[i];
        if (entry.type != abi::MemoryType::Usable) {
            exclude_range(entry.base, entry.length);
        }
    }

    // Low memory is never returned to the kernel.
    exclude_range(0, 1024 * 1024);

    // Explicit reservations protect kernel backing pages even if the firmware
    // map incorrectly reports them as conventional memory.
    for (u32 i = 0; i < boot_info->kernel_segment_count; ++i) {
        const auto& segment = segments[i];
        if (segment.mapped_size == 0) {
            clear_state();
            return false;
        }
        exclude_range(segment.physical_address, segment.mapped_size);
    }

    // Keep BootInfo and the arrays it references unavailable to the allocator.
    exclude_range(reinterpret_cast<u64>(boot_info), sizeof(abi::BootInfo));
    exclude_range(boot_info->memory_map_address,
                  boot_info->memory_map_count * sizeof(abi::MemoryMapEntry));
    exclude_range(boot_info->kernel_segments_address,
                  boot_info->kernel_segment_count * sizeof(abi::KernelSegment));

    build_free_blocks();
    initialized = true;
    return true;
}

u64 allocate(u8 requested_order) {
    zenith::kernel::synchronization::LockGuard guard(pmm_lock);
    if (!initialized || requested_order > kMaximumOrder) return 0;

    u8 found_order = requested_order;
    u64 index = 0;
    while (found_order <= kMaximumOrder && !find_free_block(found_order, index)) {
        ++found_order;
    }
    if (found_order > kMaximumOrder) return 0;

    clear_free_block(found_order, index);
    free_hint[found_order] = (index + 1) % block_count(found_order);

    while (found_order > requested_order) {
        --found_order;
        index *= 2;
        set_free_block(found_order, index + 1);
    }

    const u64 first_frame = index << requested_order;
    const u64 frame_count = 1ULL << requested_order;
    allocated_order[first_frame] = requested_order;
    for (u64 i = 1; i < frame_count; ++i) {
        allocated_order[first_frame + i] = kAllocatedInterior;
    }
    free_frames -= frame_count;
    return first_frame * kPageSize;
}

bool release(u64 physical_address, u8 order) {
    zenith::kernel::synchronization::LockGuard guard(pmm_lock);
    if (!initialized || order > kMaximumOrder ||
        physical_address == 0 ||
        (physical_address & (kPageSize - 1)) != 0 ||
        physical_address >= kMaximumManagedAddress) {
        return false;
    }

    const u64 frame_count = 1ULL << order;
    const u64 first_frame = physical_address / kPageSize;
    if ((first_frame & (frame_count - 1)) != 0 ||
        first_frame + frame_count > kFrameCount ||
        allocated_order[first_frame] != order) {
        return false;
    }
    for (u64 i = 1; i < frame_count; ++i) {
        if (allocated_order[first_frame + i] != kAllocatedInterior) return false;
    }

    for (u64 i = 0; i < frame_count; ++i) {
        allocated_order[first_frame + i] = kNotAllocated;
    }
    free_frames += frame_count;

    u64 index = first_frame >> order;
    while (order < kMaximumOrder) {
        const u64 buddy = index ^ 1ULL;
        if (!free_block(order, buddy)) break;
        clear_free_block(order, buddy);
        index >>= 1;
        ++order;
    }
    set_free_block(order, index);
    return true;
}

u64 allocate_frame() {
    return allocate(0);
}

bool free_frame(u64 physical_address) {
    return release(physical_address, 0);
}

Statistics statistics() {
    zenith::kernel::synchronization::LockGuard guard(pmm_lock);
    return {
        kFrameCount,
        managed_frames,
        free_frames,
        managed_frames - free_frames,
        kMaximumManagedAddress
    };
}

bool is_managed(u64 physical_address) {
    zenith::kernel::synchronization::LockGuard guard(pmm_lock);
    if (!initialized || (physical_address & (kPageSize - 1)) != 0 ||
        physical_address >= kMaximumManagedAddress) {
        return false;
    }
    return managed(physical_address / kPageSize);
}

bool is_allocated(u64 physical_address) {
    zenith::kernel::synchronization::LockGuard guard(pmm_lock);
    if (!initialized || (physical_address & (kPageSize - 1)) != 0 ||
        physical_address >= kMaximumManagedAddress) return false;
    const u64 frame = physical_address / kPageSize;
    return managed(frame) && allocated_order[frame] != kNotAllocated;
}

}
