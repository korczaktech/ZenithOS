#pragma once

#include <zenith/abi/boot_info.hpp>
#include <zenith/types.hpp>

namespace zenith::mm::physical {

inline constexpr u64 kPageSize = 4096;
inline constexpr u64 kMaximumManagedAddress = 64ULL * 1024 * 1024 * 1024;

struct Statistics {
    u64 total_frames;
    u64 managed_frames;
    u64 free_frames;
    u64 allocated_frames;
    u64 maximum_address;
};

// Initializes the single-core PMM from the final UEFI memory map.
// Reserved, firmware, device, kernel, and boot metadata pages are never freed.
bool initialize(const abi::BootInfo* boot_info);

// Returns a zeroed-state-independent physical frame address, or zero on failure.
// The caller owns the returned frame and must initialize its contents before use.
u64 allocate_frame();

// Releases a frame allocated by allocate_frame(). Invalid, reserved, unaligned,
// and already-free frames are rejected.
bool free_frame(u64 physical_address);

Statistics statistics();
bool is_managed(u64 physical_address);

}
