#pragma once

#include <zenith/types.hpp>

namespace zenith::mm::heap {

inline constexpr u64 kHeapCapacity = 2ULL * 1024 * 1024;
inline constexpr u64 kMinimumAlignment = 16;
inline constexpr u64 kMaximumAlignment = 4096;

struct Statistics {
    u64 capacity;
    u64 used_bytes;
    u64 free_bytes;
    u64 peak_used_bytes;
    u64 allocation_count;
    u64 free_block_count;
    u64 largest_free_block;
    u64 failed_allocations;
    u64 invalid_frees;
    u64 corruption_events;
    bool initialized;
};

// Initializes the fixed, page-aligned kernel heap arena exactly once.
bool initialize();

// Returns an aligned allocation or nullptr. Alignment must be a power of two
// between 16 and 4096 bytes. Zero-sized allocations are rejected.
void* allocate(u64 size, u64 alignment = kMinimumAlignment);
void* allocate_zeroed(u64 count, u64 size,
                      u64 alignment = kMinimumAlignment);
bool deallocate(void* address);

// Reallocates without losing the original block if allocation fails.
// A zero new size frees the old block and returns nullptr.
void* reallocate(void* address, u64 new_size);

bool owns(const void* address);
bool validate();
Statistics statistics();

}
