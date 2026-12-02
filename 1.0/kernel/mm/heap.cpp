#include <zenith/mm/heap.hpp>

namespace zenith::mm::heap {
namespace {

constexpr u64 kAllocated = 1ULL;
constexpr u64 kFlagMask = 0xFULL;
constexpr u64 kHeaderMagic = 0x5A454E4954484845ULL;
constexpr u64 kGuardMagic = 0xA17E5AFEDEADC0DEULL;
constexpr u64 kGuardSize = sizeof(u64);
constexpr u64 kHeaderSize = 48;
constexpr u64 kMinimumBlockSize = 80;
constexpr u64 kHeapMask = ~(kFlagMask);

struct alignas(16) Block {
    u64 size_flags;
    u64 previous_size;
    u64 requested_size;
    u64 magic;
    Block* previous_free;
    Block* next_free;
};

static_assert(sizeof(Block) == kHeaderSize);
static_assert(kHeapCapacity % 16 == 0);

alignas(4096) u8 heap_storage[kHeapCapacity];
Block* free_head = nullptr;
u64 used_bytes = 0;
u64 peak_used_bytes = 0;
u64 allocation_count = 0;
u64 failed_allocations = 0;
u64 invalid_frees = 0;
u64 corruption_events = 0;
bool initialized = false;

u64 block_size(const Block* block) {
    return block->size_flags & kHeapMask;
}

bool is_allocated(const Block* block) {
    return (block->size_flags & kAllocated) != 0;
}

u64 heap_begin() {
    return reinterpret_cast<u64>(heap_storage);
}

u64 heap_end() {
    return heap_begin() + kHeapCapacity;
}

bool inside_heap(u64 address) {
    return address >= heap_begin() && address < heap_end();
}

u64 align_up(u64 value, u64 alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

u64 header_magic(const Block* block) {
    return kHeaderMagic ^ reinterpret_cast<u64>(block) ^
        block->size_flags ^ block->previous_size ^ block->requested_size;
}

void set_header(Block* block, u64 size, u64 previous_size,
                u64 requested_size, bool allocated) {
    block->size_flags = size | (allocated ? kAllocated : 0);
    block->previous_size = previous_size;
    block->requested_size = requested_size;
    block->previous_free = nullptr;
    block->next_free = nullptr;
    block->magic = header_magic(block);
}

bool valid_header(const Block* block) {
    const u64 address = reinterpret_cast<u64>(block);
    if (!inside_heap(address) || (address & 0xFULL) != 0 ||
        address > heap_end() - kHeaderSize) return false;
    const u64 size = block_size(block);
    if (size < kHeaderSize + 16 || (size & 0xFULL) != 0 ||
        size > heap_end() - address) return false;
    if (is_allocated(block)) {
        if (block->requested_size == 0 ||
            block->requested_size > size - kHeaderSize - kGuardSize) return false;
    } else if (block->requested_size != 0) {
        return false;
    }
    return block->magic == header_magic(block);
}

Block* next_block(Block* block) {
    const u64 address = reinterpret_cast<u64>(block) + block_size(block);
    return address < heap_end() ? reinterpret_cast<Block*>(address) : nullptr;
}

void update_next_previous(Block* block) {
    Block* next = next_block(block);
    if (next) {
        next->previous_size = block_size(block);
        next->magic = header_magic(next);
    }
}

void insert_free(Block* block) {
    block->previous_free = nullptr;
    block->next_free = free_head;
    if (free_head) free_head->previous_free = block;
    free_head = block;
}

void remove_free(Block* block) {
    if (block->previous_free) block->previous_free->next_free = block->next_free;
    else free_head = block->next_free;
    if (block->next_free) block->next_free->previous_free = block->previous_free;
    block->previous_free = nullptr;
    block->next_free = nullptr;
}

void write_guard(Block* block) {
    const u64 guard = kGuardMagic ^
        (reinterpret_cast<u64>(block) + kHeaderSize) ^
        block->requested_size;
    auto* output = reinterpret_cast<u8*>(
        reinterpret_cast<u64>(block) + kHeaderSize + block->requested_size);
    for (u64 i = 0; i < kGuardSize; ++i)
        output[i] = static_cast<u8>(guard >> (i * 8));
}

bool guard_valid(const Block* block) {
    const u64 guard = kGuardMagic ^
        (reinterpret_cast<u64>(block) + kHeaderSize) ^
        block->requested_size;
    const auto* input = reinterpret_cast<const u8*>(
        reinterpret_cast<u64>(block) + kHeaderSize + block->requested_size);
    for (u64 i = 0; i < kGuardSize; ++i) {
        if (input[i] != static_cast<u8>(guard >> (i * 8))) return false;
    }
    return true;
}

void fill_bytes(void* address, u8 value, u64 count) {
    auto* output = static_cast<u8*>(address);
    for (u64 i = 0; i < count; ++i) output[i] = value;
}

void copy_bytes(void* destination, const void* source, u64 count) {
    auto* output = static_cast<u8*>(destination);
    const auto* input = static_cast<const u8*>(source);
    for (u64 i = 0; i < count; ++i) output[i] = input[i];
}

bool valid_alignment(u64 alignment) {
    return alignment >= kMinimumAlignment &&
           alignment <= kMaximumAlignment &&
           (alignment & (alignment - 1)) == 0;
}

bool allocation_layout(Block* free_block, u64 requested, u64 alignment,
                       u64& prefix, u64& allocation_size) {
    const u64 address = reinterpret_cast<u64>(free_block);
    u64 user = align_up(address + kHeaderSize, alignment);
    prefix = user - kHeaderSize - address;
    if (prefix != 0 && prefix < kMinimumBlockSize) {
        user = align_up(user + (kMinimumBlockSize - prefix), alignment);
        prefix = user - kHeaderSize - address;
    }

    if (requested > ~0ULL - kHeaderSize - kGuardSize) return false;
    allocation_size = align_up(kHeaderSize + requested + kGuardSize, 16);
    const u64 available = block_size(free_block);
    if (prefix > available || allocation_size > available - prefix) return false;

    const u64 suffix = available - prefix - allocation_size;
    if (suffix != 0 && suffix < kMinimumBlockSize) allocation_size += suffix;
    return true;
}

}

bool initialize() {
    if (initialized) return false;
    const u64 capacity = kHeapCapacity & ~0xFULL;
    auto* first = reinterpret_cast<Block*>(heap_storage);
    set_header(first, capacity, 0, 0, false);
    free_head = first;
    used_bytes = 0;
    peak_used_bytes = 0;
    allocation_count = 0;
    failed_allocations = 0;
    invalid_frees = 0;
    corruption_events = 0;
    initialized = true;
    return true;
}

void* allocate(u64 size, u64 alignment) {
    if (!initialized || size == 0 || !valid_alignment(alignment)) {
        if (initialized) ++failed_allocations;
        return nullptr;
    }
    if (size > kHeapCapacity - kHeaderSize - kGuardSize) {
        ++failed_allocations;
        return nullptr;
    }

    for (Block* candidate = free_head; candidate; candidate = candidate->next_free) {
        if (!valid_header(candidate) || is_allocated(candidate)) {
            ++corruption_events;
            return nullptr;
        }

        u64 prefix = 0;
        u64 allocation_size = 0;
        if (!allocation_layout(candidate, size, alignment, prefix, allocation_size))
            continue;

        const u64 original_size = block_size(candidate);
        const u64 original_previous = candidate->previous_size;
        remove_free(candidate);

        Block* allocated = candidate;
        if (prefix != 0) {
            set_header(candidate, prefix, original_previous, 0, false);
            insert_free(candidate);
            allocated = reinterpret_cast<Block*>(
                reinterpret_cast<u64>(candidate) + prefix);
        }

        const u64 suffix = original_size - prefix - allocation_size;
        set_header(allocated, allocation_size, prefix ? prefix : original_previous,
                   size, true);

        if (suffix != 0) {
            auto* remainder = reinterpret_cast<Block*>(
                reinterpret_cast<u64>(allocated) + allocation_size);
            set_header(remainder, suffix, allocation_size, 0, false);
            insert_free(remainder);
            update_next_previous(remainder);
        } else {
            update_next_previous(allocated);
        }

        auto* result = reinterpret_cast<u8*>(allocated) + kHeaderSize;
        fill_bytes(result, 0xCC, size);
        write_guard(allocated);
        used_bytes += size;
        if (used_bytes > peak_used_bytes) peak_used_bytes = used_bytes;
        ++allocation_count;
        return result;
    }

    ++failed_allocations;
    return nullptr;
}

void* allocate_zeroed(u64 count, u64 size, u64 alignment) {
    if (size != 0 && count > ~0ULL / size) {
        if (initialized) ++failed_allocations;
        return nullptr;
    }
    const u64 total = count * size;
    if (total == 0) return nullptr;
    void* result = allocate(total, alignment);
    if (result) fill_bytes(result, 0, total);
    return result;
}

bool deallocate(void* address) {
    if (!address) return true;
    if (!initialized) return false;

    const u64 user_address = reinterpret_cast<u64>(address);
    if (user_address < heap_begin() + kHeaderSize ||
        user_address >= heap_end()) {
        ++invalid_frees;
        return false;
    }

    auto* block = reinterpret_cast<Block*>(user_address - kHeaderSize);
    if (!valid_header(block) || !is_allocated(block) ||
        reinterpret_cast<u64>(block) + kHeaderSize != user_address) {
        ++invalid_frees;
        return false;
    }
    if (!guard_valid(block)) {
        ++corruption_events;
        return false;
    }

    const u64 released_size = block->requested_size;
    fill_bytes(address, 0xDD, released_size);
    used_bytes -= released_size;
    --allocation_count;

    u64 combined_size = block_size(block);
    u64 previous_size = block->previous_size;
    set_header(block, combined_size, previous_size, 0, false);

    if (previous_size != 0) {
        auto* previous = reinterpret_cast<Block*>(
            reinterpret_cast<u64>(block) - previous_size);
        if (!valid_header(previous) ||
            reinterpret_cast<u64>(previous) + block_size(previous) !=
                reinterpret_cast<u64>(block)) {
            ++corruption_events;
            return false;
        }
        if (!is_allocated(previous)) {
            remove_free(previous);
            combined_size += block_size(previous);
            previous_size = previous->previous_size;
            block = previous;
            set_header(block, combined_size, previous_size, 0, false);
        }
    }

    Block* next = reinterpret_cast<Block*>(
        reinterpret_cast<u64>(block) + combined_size);
    if (reinterpret_cast<u64>(next) < heap_end()) {
        if (!valid_header(next)) {
            ++corruption_events;
            return false;
        }
        if (!is_allocated(next)) {
            remove_free(next);
            combined_size += block_size(next);
            set_header(block, combined_size, previous_size, 0, false);
        }
    }

    update_next_previous(block);
    insert_free(block);
    return true;
}

void* reallocate(void* address, u64 new_size) {
    if (!address) return allocate(new_size);
    if (new_size == 0) {
        deallocate(address);
        return nullptr;
    }
    if (!owns(address)) {
        ++invalid_frees;
        return nullptr;
    }

    auto* block = reinterpret_cast<Block*>(
        reinterpret_cast<u64>(address) - kHeaderSize);
    const u64 old_size = block->requested_size;
    if (new_size <= old_size) {
        block->requested_size = new_size;
        block->magic = header_magic(block);
        used_bytes -= old_size - new_size;
        write_guard(block);
        return address;
    }

    void* replacement = allocate(new_size);
    if (!replacement) return nullptr;
    copy_bytes(replacement, address, old_size);
    if (!deallocate(address)) {
        deallocate(replacement);
        return nullptr;
    }
    return replacement;
}

bool owns(const void* address) {
    if (!initialized || !address) return false;
    const u64 user_address = reinterpret_cast<u64>(address);
    if (user_address < heap_begin() + kHeaderSize ||
        user_address >= heap_end()) return false;
    auto* block = reinterpret_cast<const Block*>(user_address - kHeaderSize);
    return valid_header(block) && is_allocated(block) &&
           reinterpret_cast<u64>(block) + kHeaderSize == user_address &&
           guard_valid(block);
}

bool validate() {
    if (!initialized || !free_head) return false;

    u64 cursor = heap_begin();
    u64 previous_size = 0;
    u64 counted_used = 0;
    u64 physical_free_count = 0;
    bool previous_was_free = false;
    bool valid = true;

    while (cursor < heap_end()) {
        auto* block = reinterpret_cast<Block*>(cursor);
        if (!valid_header(block) || block->previous_size != previous_size) {
            valid = false;
            break;
        }
        const u64 size = block_size(block);
        if (is_allocated(block)) {
            if (!guard_valid(block)) valid = false;
            counted_used += block->requested_size;
            previous_was_free = false;
        } else {
            ++physical_free_count;
            if (previous_was_free || block->requested_size != 0) valid = false;
            previous_was_free = true;
        }
        previous_size = size;
        cursor += size;
    }
    if (cursor != heap_end() || counted_used != used_bytes) valid = false;

    u64 list_count = 0;
    Block* previous = nullptr;
    for (Block* block = free_head; block; block = block->next_free) {
        if (++list_count > kHeapCapacity / kMinimumBlockSize ||
            !valid_header(block) || is_allocated(block) ||
            block->previous_free != previous) {
            valid = false;
            break;
        }
        previous = block;
    }
    if (list_count != physical_free_count) valid = false;

    if (!valid) ++corruption_events;
    return valid;
}

Statistics statistics() {
    Statistics result{};
    result.capacity = kHeapCapacity;
    result.used_bytes = used_bytes;
    result.peak_used_bytes = peak_used_bytes;
    result.allocation_count = allocation_count;
    result.failed_allocations = failed_allocations;
    result.invalid_frees = invalid_frees;
    result.corruption_events = corruption_events;
    result.initialized = initialized;

    if (!initialized) return result;
    u64 cursor = heap_begin();
    while (cursor < heap_end()) {
        auto* block = reinterpret_cast<Block*>(cursor);
        if (!valid_header(block)) {
            ++result.corruption_events;
            break;
        }
        if (!is_allocated(block)) {
            const u64 available = block_size(block) - kHeaderSize;
            result.free_bytes += available;
            ++result.free_block_count;
            if (available > result.largest_free_block)
                result.largest_free_block = available;
        }
        cursor += block_size(block);
    }
    return result;
}

}
