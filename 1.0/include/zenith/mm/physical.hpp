#pragma once

#include <zenith/abi/boot_info.hpp>
#include <zenith/types.hpp>

namespace zenith::mm::physical {

inline constexpr u64 kPageSize = 4096;
inline constexpr u64 kMaximumManagedAddress = 64ULL * 1024 * 1024 * 1024;
inline constexpr u8 kMaximumOrder = 24;

struct Statistics {
    u64 total_frames;
    u64 managed_frames;
    u64 free_frames;
    u64 allocated_frames;
    u64 maximum_address;
};

// Initializes the buddy allocator from the final UEFI memory map.
// Only complete 4 KiB pages of UEFI-conventional RAM are eligible.
bool initialize(const abi::BootInfo* boot_info);

// Allocates 2^order contiguous, naturally aligned 4 KiB frames.
// Returns the physical base address, or zero on failure.
u64 allocate(u8 order);
bool release(u64 physical_address, u8 order);

// Order-zero convenience functions.
u64 allocate_frame();
bool free_frame(u64 physical_address);

Statistics statistics();
bool is_managed(u64 physical_address);
bool is_allocated(u64 physical_address);

}
