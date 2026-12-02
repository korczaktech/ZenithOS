#include <zenith/mm/heap.hpp>
#include <stdio.h>

namespace {
using zenith::mm::heap::Statistics;

int failures = 0;

void check(bool condition, const char* name) {
    if (condition) {
        printf("PASS: %s\n", name);
    } else {
        printf("FAIL: %s\n", name);
        ++failures;
    }
}

bool all_zero(const unsigned char* data, unsigned long long size) {
    for (unsigned long long i = 0; i < size; ++i)
        if (data[i] != 0) return false;
    return true;
}
}

int main() {
    using namespace zenith::mm::heap;

    check(initialize(), "initializes heap once");
    check(!initialize(), "rejects repeated initialization");
    check(validate(), "initial heap metadata is valid");

    Statistics initial = statistics();
    check(initial.initialized && initial.capacity == kHeapCapacity &&
          initial.allocation_count == 0 && initial.free_block_count == 1,
          "reports initial heap statistics");

    void* small = allocate(1);
    check(small && (reinterpret_cast<unsigned long long>(small) % 16) == 0 &&
          owns(small), "allocates minimum aligned object");

    void* aligned = allocate(257, 64);
    check(aligned && (reinterpret_cast<unsigned long long>(aligned) % 64) == 0,
          "supports 64-byte alignment");

    void* page_aligned = allocate(300, 4096);
    check(page_aligned &&
          (reinterpret_cast<unsigned long long>(page_aligned) % 4096) == 0,
          "supports page alignment");

    auto* zeroed = static_cast<unsigned char*>(allocate_zeroed(32, 4, 32));
    check(zeroed && (reinterpret_cast<unsigned long long>(zeroed) % 32) == 0 &&
          all_zero(zeroed, 128), "allocates and clears zeroed arrays");

    check(!allocate(0), "rejects zero-sized allocation");
    check(!allocate(64, 24), "rejects non-power-of-two alignment");
    check(!allocate(64, 8), "rejects alignment below minimum");
    check(!allocate(kHeapCapacity), "rejects allocation larger than arena");
    check(!allocate_zeroed(~0ULL, 2), "rejects calloc multiplication overflow");

    auto* interior = static_cast<unsigned char*>(small) + 1;
    check(!owns(interior), "does not own interior pointers");
    check(!deallocate(interior), "rejects freeing interior pointers");

    check(deallocate(small), "frees small allocation");
    check(!deallocate(small), "rejects double free");
    check(deallocate(aligned), "frees aligned allocation");
    check(deallocate(page_aligned), "frees page-aligned allocation");
    check(deallocate(zeroed), "frees zeroed allocation");
    check(deallocate(nullptr), "accepts null free");

    check(validate(), "validates split and coalesced blocks");
    Statistics after_free = statistics();
    check(after_free.allocation_count == 0 &&
          after_free.free_block_count == 1 &&
          after_free.largest_free_block == kHeapCapacity - 48,
          "coalesces the entire arena after frees");

    auto* original = static_cast<unsigned char*>(allocate(128));
    check(original != nullptr, "allocates block for reallocation");
    if (original) {
        for (unsigned long long i = 0; i < 128; ++i)
            original[i] = static_cast<unsigned char>(i);
        auto* grown = static_cast<unsigned char*>(reallocate(original, 2048));
        bool preserved = grown != nullptr;
        if (grown) {
            for (unsigned long long i = 0; i < 128; ++i)
                if (grown[i] != static_cast<unsigned char>(i)) preserved = false;
        }
        check(preserved, "reallocates larger block and preserves contents");
        if (grown) {
            auto* shrunk = static_cast<unsigned char*>(reallocate(grown, 32));
            check(shrunk == grown && owns(shrunk),
                  "shrinks allocation in place");
            check(reallocate(shrunk, 0) == nullptr && !owns(shrunk),
                  "zero-size reallocation frees the block");
        }
    }
    check(validate(), "heap remains valid after reallocations");

    const Statistics before_failure = statistics();
    check(allocate(kHeapCapacity - 48) == nullptr,
          "fails safely when no sufficiently large block exists");
    check(statistics().failed_allocations > before_failure.failed_allocations,
          "counts failed allocations");

    Statistics peak = statistics();
    check(peak.peak_used_bytes >= 128, "tracks peak requested bytes");
    check(peak.allocation_count == 0, "reports no outstanding allocations");
    check(validate(), "passes final integrity validation before stress test");

    void* slots[64]{};
    unsigned long long sizes[64]{};
    unsigned char patterns[64]{};
    unsigned int random_state = 0x13579BDFU;
    bool stress_ok = true;
    for (unsigned int operation = 0; operation < 2000; ++operation) {
        random_state = random_state * 1664525U + 1013904223U;
        const unsigned int slot = (random_state >> 16) % 64U;
        if (slots[slot]) {
            auto* bytes = static_cast<unsigned char*>(slots[slot]);
            if (bytes[0] != patterns[slot] ||
                bytes[sizes[slot] - 1] != patterns[slot]) stress_ok = false;
            if (!deallocate(slots[slot])) stress_ok = false;
            slots[slot] = nullptr;
            sizes[slot] = 0;
        } else {
            const unsigned long long size = 1 + ((random_state >> 8) % 2048U);
            const unsigned long long alignments[] = {16, 32, 64, 256};
            const unsigned long long alignment = alignments[random_state % 4U];
            slots[slot] = allocate(size, alignment);
            if (slots[slot]) {
                sizes[slot] = size;
                patterns[slot] = static_cast<unsigned char>(slot + operation);
                auto* bytes = static_cast<unsigned char*>(slots[slot]);
                bytes[0] = patterns[slot];
                bytes[size - 1] = patterns[slot];
                if ((reinterpret_cast<unsigned long long>(slots[slot]) %
                     alignment) != 0) stress_ok = false;
            }
        }
        if ((operation % 25U) == 0 && !validate()) stress_ok = false;
    }
    for (unsigned int slot = 0; slot < 64; ++slot) {
        if (slots[slot] && !deallocate(slots[slot])) stress_ok = false;
    }
    check(stress_ok && validate() && statistics().allocation_count == 0,
          "survives deterministic allocation and coalescing stress");

    // Deliberately corrupt the trailing canary as the final test. The heap
    // must detect it and refuse to release the damaged block.
    auto* guarded = static_cast<unsigned char*>(allocate(16));
    check(guarded != nullptr, "allocates canary test block");
    if (guarded) {
        guarded[16] ^= 0xFF;
        check(!owns(guarded), "detects trailing canary corruption");
        check(!deallocate(guarded), "refuses to free corrupted allocation");
        check(statistics().corruption_events != 0,
              "records memory corruption diagnostics");
    }

    return failures == 0 ? 0 : 1;
}
