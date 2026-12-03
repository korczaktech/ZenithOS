#pragma once

#include <zenith/types.hpp>

namespace zenith::mm::virtual_memory {

inline constexpr u64 kPageSize = 4096;
inline constexpr u64 kPageMask = kPageSize - 1;
inline constexpr u64 kPhysicalAddressMask = 0x000FFFFFFFFFF000ULL;
inline constexpr u64 kNoExecute = 1ULL << 63;
inline constexpr u64 kRecursivePml4Index = 510;
inline constexpr u64 kFirstUserPml4Index = 1;
inline constexpr u64 kLastUserPml4Index = 255;

struct AddressSpace {
    u64 root_physical;
};

struct PagePermissions {
    bool writable;
    bool user;
    bool executable;
};

struct PageFaultInfo {
    u64 address;
    u64 error_code;
    u64 count;
};

using PhysicalAddressResolver = void* (*)(u64 physical_address);

bool initialize(u64 boot_root_physical, PhysicalAddressResolver resolver);
bool is_initialized();

AddressSpace kernel_address_space();
bool create_address_space(AddressSpace* out_space);
bool destroy_address_space(AddressSpace* space);
bool activate_address_space(const AddressSpace& space);
u64 active_root_physical();

bool map_page(const AddressSpace& space, u64 virtual_address,
              u64 physical_address, PagePermissions permissions);
// Maps supervisor-only, uncached device MMIO in the kernel virtual range.
bool map_kernel_mmio_page(u64 virtual_address, u64 physical_address);
// Maps one identity page in low RAM for real-mode AP startup, executable and writeable.
bool map_kernel_identity_page(u64 physical_address);
bool unmap_kernel_mmio_page(u64 virtual_address, u64* old_physical_address = nullptr);
bool unmap_page(const AddressSpace& space, u64 virtual_address,
                u64* old_physical_address = nullptr);
bool protect_page(const AddressSpace& space, u64 virtual_address,
                  PagePermissions permissions);
bool translate(const AddressSpace& space, u64 virtual_address,
               u64* physical_address, PagePermissions* permissions = nullptr);

bool is_canonical(u64 virtual_address);
bool is_user_address(u64 virtual_address);

void record_page_fault(u64 address, u64 error_code);
PageFaultInfo last_page_fault();

}
