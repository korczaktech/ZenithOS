#include <zenith/mm/virtual.hpp>
#include <zenith/mm/physical.hpp>
#include <zenith/arch/x86_64/registers.hpp>
#include <zenith/kernel/spinlock.hpp>

#if !defined(ZENITH_VMM_HOST_TEST)
extern "C" void zenith_arch_tlb_shootdown(zenith::u64) __attribute__((weak));
#endif

namespace zenith::mm::virtual_memory {
namespace {

constexpr u64 kPresent = 1ULL;
constexpr u64 kWritable = 1ULL << 1;
constexpr u64 kUser = 1ULL << 2;
constexpr u64 kPageSizeBit = 1ULL << 7;
constexpr u64 kTableAddressMask = 0x000FFFFFFFFFF000ULL;
constexpr u64 kBootstrapAddressLimit = 0x100000000ULL;
constexpr u64 kKernelPml4Index = 511;
constexpr u64 kKernelMmioPml4Index = 384;
constexpr u64 kMaximumTrackedPageTables = 16384;
constexpr u64 kTrackedPhysicalFrames = kBootstrapAddressLimit / kPageSize;
constexpr u64 kPageTableBitmapWords = kTrackedPhysicalFrames / 64;

PhysicalAddressResolver address_resolver = nullptr;
u64 kernel_root = 0;
u64 page_fault_count = 0;
u64 page_fault_address = 0;
u64 page_fault_error = 0;
u64 page_table_frames[kMaximumTrackedPageTables]{};
u64 page_table_frame_bitmap[kPageTableBitmapWords]{};
u64 page_table_frame_count = 0;
bool ready = false;
zenith::kernel::synchronization::Spinlock vmm_lock;

bool is_page_table_frame(u64 physical_address);

void* resolve(u64 physical_address) {
    if (!address_resolver || physical_address >= kBootstrapAddressLimit ||
        (physical_address & kPageMask) != 0) {
        return nullptr;
    }
    return address_resolver(physical_address);
}

u64* table(u64 physical_address) {
    return static_cast<u64*>(resolve(physical_address));
}

bool valid_space_root(u64 root_physical) {
    if (root_physical != kernel_root && !is_page_table_frame(root_physical)) return false;
    auto* root = table(root_physical);
    return root && (root[kRecursivePml4Index] & kPresent) &&
           (root[kRecursivePml4Index] & kTableAddressMask) == root_physical;
}

bool is_page_table_frame(u64 physical_address) {
    if (physical_address >= kBootstrapAddressLimit ||
        (physical_address & kPageMask) != 0) return false;
    const u64 frame = physical_address / kPageSize;
    return (page_table_frame_bitmap[frame / 64] &
            (1ULL << (frame % 64))) != 0;
}

bool release_table_frame(u64 physical_address) {
    for (u64 i = 0; i < page_table_frame_count; ++i) {
        if (page_table_frames[i] == physical_address) {
            if (!physical::free_frame(physical_address)) return false;
            const u64 frame = physical_address / kPageSize;
            page_table_frame_bitmap[frame / 64] &= ~(1ULL << (frame % 64));
            page_table_frames[i] = page_table_frames[page_table_frame_count - 1];
            --page_table_frame_count;
            return true;
        }
    }
    return false;
}

u64 allocate_table() {
    const u64 physical_address = physical::allocate_frame();
    if (!physical_address || physical_address >= kBootstrapAddressLimit) {
        if (physical_address) physical::free_frame(physical_address);
        return 0;
    }
    auto* entries = table(physical_address);
    if (!entries || page_table_frame_count == kMaximumTrackedPageTables) {
        physical::free_frame(physical_address);
        return 0;
    }
    for (u64 i = 0; i < 512; ++i) entries[i] = 0;
    page_table_frames[page_table_frame_count++] = physical_address;
    const u64 frame = physical_address / kPageSize;
    page_table_frame_bitmap[frame / 64] |= 1ULL << (frame % 64);
    return physical_address;
}

bool valid_permissions(PagePermissions permissions) {
    return !(permissions.writable && permissions.executable);
}

bool valid_user_virtual(u64 address) {
    const u64 index = (address >> 39) & 0x1FF;
    return is_user_address(address) &&
           index >= kFirstUserPml4Index &&
           index <= kLastUserPml4Index;
}

bool ensure_child(u64* parent, u64 index, bool user, u64*& child,
                  u64* created_physical = nullptr) {
    if (created_physical) *created_physical = 0;
    u64 entry = parent[index];
    if (!(entry & kPresent)) {
        const u64 physical = allocate_table();
        if (!physical) return false;
        entry = physical | kPresent | kWritable;
        if (user) entry |= kUser;
        parent[index] = entry;
        if (created_physical) *created_physical = physical;
    } else {
        if (entry & kPageSizeBit) return false;
        if (user) {
            entry |= kUser;
            parent[index] = entry;
        }
    }
    child = table(entry & kTableAddressMask);
    if (!child && created_physical && *created_physical) {
        parent[index] = 0;
        release_table_frame(*created_physical);
        *created_physical = 0;
    }
    return child != nullptr;
}

bool find_leaf(const AddressSpace& space, u64 virtual_address,
               u64** leaf, u64* entries_out = nullptr) {
    if (!space.root_physical || (space.root_physical & kPageMask)) return false;
    auto* pml4 = table(space.root_physical);
    if (!pml4) return false;

    const u64 i4 = (virtual_address >> 39) & 0x1FF;
    const u64 i3 = (virtual_address >> 30) & 0x1FF;
    const u64 i2 = (virtual_address >> 21) & 0x1FF;
    const u64 i1 = (virtual_address >> 12) & 0x1FF;

    const u64 e4 = pml4[i4];
    if (!(e4 & kPresent) || (e4 & kPageSizeBit)) return false;
    auto* pdpt = table(e4 & kTableAddressMask);
    if (!pdpt) return false;

    const u64 e3 = pdpt[i3];
    if (!(e3 & kPresent) || (e3 & kPageSizeBit)) return false;
    auto* pd = table(e3 & kTableAddressMask);
    if (!pd) return false;

    const u64 e2 = pd[i2];
    if (!(e2 & kPresent) || (e2 & kPageSizeBit)) return false;
    auto* pt = table(e2 & kTableAddressMask);
    if (!pt) return false;

    if (leaf) *leaf = &pt[i1];
    if (entries_out) *entries_out = e4 & e3 & e2;
    return true;
}

void invalidate_if_active(const AddressSpace& space, u64 virtual_address) {
    if (active_root_physical() == space.root_physical) {
#ifdef ZENITH_VMM_HOST_TEST
        (void)virtual_address;
#else
        arch::x86_64::invalidate_page(reinterpret_cast<const void*>(virtual_address));
        if(zenith_arch_tlb_shootdown)
            zenith_arch_tlb_shootdown(virtual_address);
#endif
    }
}

bool free_table_tree(u64 physical_address, u8 level) {
    auto* entries = table(physical_address);
    if (!entries) return false;

    if (level > 1) {
        for (u64 i = 0; i < 512; ++i) {
            const u64 entry = entries[i];
            if (!(entry & kPresent) || (entry & kPageSizeBit)) continue;
            if (!free_table_tree(entry & kTableAddressMask,
                                 static_cast<u8>(level - 1))) return false;
        }
    }
    return release_table_frame(physical_address);
}

bool install_null_guard(u64* pml4) {
    if (!(pml4[0] & kPresent)) return true;
    auto* pdpt = table(pml4[0] & kTableAddressMask);
    if (!pdpt || !(pdpt[0] & kPresent) || (pdpt[0] & kPageSizeBit)) return false;
    auto* pd = table(pdpt[0] & kTableAddressMask);
    if (!pd || !(pd[0] & kPresent)) return false;

    u64* pt = nullptr;
    if (pd[0] & kPageSizeBit) {
        const u64 pt_physical = allocate_table();
        if (!pt_physical) return false;
        pt = table(pt_physical);
        if (!pt) {
            release_table_frame(pt_physical);
            return false;
        }
        for (u64 i = 0; i < 512; ++i) {
            pt[i] = i < 16 ? 0 :
                (i * kPageSize) | kPresent | kWritable | kNoExecute;
        }
        pd[0] = pt_physical | kPresent | kWritable;
    } else {
        pt = table(pd[0] & kTableAddressMask);
        if (!pt) return false;
        for (u64 i = 0; i < 16; ++i) pt[i] = 0;
    }
    return true;
}

}

bool is_canonical(u64 address) {
    const u64 upper = address >> 48;
    const bool sign = ((address >> 47) & 1ULL) != 0;
    return sign ? upper == 0xFFFF : upper == 0;
}

bool is_user_address(u64 address) {
    return is_canonical(address) && ((address >> 47) & 1ULL) == 0;
}

bool initialize(u64 boot_root_physical, PhysicalAddressResolver resolver) {
    zenith::kernel::synchronization::LockGuard guard(vmm_lock);
    if (ready || !resolver || !boot_root_physical ||
        (boot_root_physical & kPageMask) ||
        boot_root_physical >= kBootstrapAddressLimit) return false;

    address_resolver = resolver;
    for (u64 i = 0; i < kPageTableBitmapWords; ++i) page_table_frame_bitmap[i] = 0;
    page_table_frame_count = 0;
    auto* root = table(boot_root_physical);
    if (!root) {
        address_resolver = nullptr;
        return false;
    }

    if (root[kRecursivePml4Index] & kPresent) {
        address_resolver = nullptr;
        return false;
    }

    kernel_root = boot_root_physical;
    if (!install_null_guard(root)) {
        kernel_root = 0;
        address_resolver = nullptr;
        return false;
    }
    root[kRecursivePml4Index] = kernel_root | kPresent | kWritable;
#ifndef ZENITH_VMM_HOST_TEST
    arch::x86_64::write_cr3(kernel_root);
#endif
    ready = true;
    return true;
}

bool is_initialized() {
    return ready;
}

AddressSpace kernel_address_space() {
    return {kernel_root};
}

bool create_address_space(AddressSpace* out_space) {
    zenith::kernel::synchronization::LockGuard guard(vmm_lock);
    if (!ready || !out_space) return false;
    const u64 root_physical = allocate_table();
    if (!root_physical) return false;

    auto* root = table(root_physical);
    auto* kernel = table(kernel_root);
    if (!root || !kernel) {
        release_table_frame(root_physical);
        return false;
    }

    // Share the low identity map, the higher-half kernel image, and all
    // supervisor-only device/MMIO slots. User mappings occupy PML4 slots 1..255.
    root[0] = kernel[0];
    for (u64 index = 256; index < kRecursivePml4Index; ++index)
        root[index] = kernel[index];
    root[kKernelPml4Index] = kernel[kKernelPml4Index];
    root[kRecursivePml4Index] = root_physical | kPresent | kWritable;
    *out_space = {root_physical};
    return true;
}

bool destroy_address_space(AddressSpace* space) {
    zenith::kernel::synchronization::LockGuard guard(vmm_lock);
    if (!ready || !space || !space->root_physical ||
        !valid_space_root(space->root_physical) ||
        space->root_physical == kernel_root ||
        space->root_physical == active_root_physical()) return false;

    auto* root = table(space->root_physical);
    if (!root) return false;

    for (u64 i = kFirstUserPml4Index; i <= kLastUserPml4Index; ++i) {
        const u64 entry = root[i];
        if (!(entry & kPresent)) continue;
        if (!free_table_tree(entry & kTableAddressMask, 3)) return false;
        root[i] = 0;
    }

    const u64 root_physical = space->root_physical;
    if (!release_table_frame(root_physical)) return false;
    space->root_physical = 0;
    return true;
}

bool activate_address_space(const AddressSpace& space) {
    zenith::kernel::synchronization::LockGuard guard(vmm_lock);
    if (!ready || !valid_space_root(space.root_physical)) return false;
#ifdef ZENITH_VMM_HOST_TEST
    extern u64 zenith_vmm_test_active_root;
    zenith_vmm_test_active_root = space.root_physical;
#else
    arch::x86_64::write_cr3(space.root_physical);
#endif
    return true;
}

u64 active_root_physical() {
#ifdef ZENITH_VMM_HOST_TEST
    extern u64 zenith_vmm_test_active_root;
    return zenith_vmm_test_active_root;
#else
    return arch::x86_64::read_cr3() & kTableAddressMask;
#endif
}

bool map_page(const AddressSpace& space, u64 virtual_address,
              u64 physical_address, PagePermissions permissions) {
    zenith::kernel::synchronization::LockGuard guard(vmm_lock);
    if (!ready || !valid_space_root(space.root_physical) ||
        (virtual_address & kPageMask) ||
        (physical_address & kPageMask) ||
        (physical_address & ~kPhysicalAddressMask) ||
        !is_canonical(virtual_address) ||
        !valid_permissions(permissions) ||
        !physical::is_allocated(physical_address) ||
        (permissions.user && is_page_table_frame(physical_address))) return false;

    const u64 pml4_index = (virtual_address >> 39) & 0x1FF;
    // This API manages only private user-range slots. Supervisor-only leaves
    // are allowed there for guards; shared kernel mappings remain immutable.
    if (!valid_user_virtual(virtual_address)) return false;

    auto* pml4 = table(space.root_physical);
    if (!pml4) return false;
    u64* pdpt = nullptr;
    u64* pd = nullptr;
    u64* pt = nullptr;
    const u64 i4 = pml4_index;
    const u64 i3 = (virtual_address >> 30) & 0x1FF;
    const u64 i2 = (virtual_address >> 21) & 0x1FF;
    const u64 i1 = (virtual_address >> 12) & 0x1FF;

    u64 created_pdpt = 0;
    u64 created_pd = 0;
    u64 created_pt = 0;
    if (!ensure_child(pml4, i4, permissions.user, pdpt, &created_pdpt)) return false;
    if (!ensure_child(pdpt, i3, permissions.user, pd, &created_pd)) {
        if (created_pdpt) { pml4[i4] = 0; release_table_frame(created_pdpt); }
        return false;
    }
    if (!ensure_child(pd, i2, permissions.user, pt, &created_pt)) {
        if (created_pd) { pdpt[i3] = 0; release_table_frame(created_pd); }
        if (created_pdpt) { pml4[i4] = 0; release_table_frame(created_pdpt); }
        return false;
    }

    if (pt[i1] & kPresent) return false;
    u64 entry = physical_address | kPresent;
    if (permissions.writable) entry |= kWritable;
    if (permissions.user) entry |= kUser;
    if (!permissions.executable) entry |= kNoExecute;
    pt[i1] = entry;
    invalidate_if_active(space, virtual_address);
    return true;
}

bool map_kernel_mmio_page(u64 virtual_address, u64 physical_address) {
    zenith::kernel::synchronization::LockGuard guard(vmm_lock);
    if (!ready || !valid_space_root(kernel_root) ||
        (virtual_address & kPageMask) || (physical_address & kPageMask) ||
        (physical_address & ~kPhysicalAddressMask) ||
        !is_canonical(virtual_address)) return false;
    const u64 pml4_index = (virtual_address >> 39) & 0x1FF;
    // Keep all dynamic device MMIO under the shared kernel MMIO PML4 slot.
    if (pml4_index != kKernelMmioPml4Index) return false;
    auto* pml4 = table(kernel_root);
    if (!pml4) return false;
    u64* pdpt = nullptr;
    u64* pd = nullptr;
    u64* pt = nullptr;
    const u64 i3 = (virtual_address >> 30) & 0x1FF;
    const u64 i2 = (virtual_address >> 21) & 0x1FF;
    const u64 i1 = (virtual_address >> 12) & 0x1FF;
    if (!ensure_child(pml4, pml4_index, false, pdpt)) return false;
    if (!ensure_child(pdpt, i3, false, pd)) return false;
    if (!ensure_child(pd, i2, false, pt)) return false;
    if (pt[i1] & kPresent) return false;
    // PCD|PWT make device registers uncached/write-through.
    pt[i1] = (physical_address & kTableAddressMask) |
             kPresent | kWritable | (1ULL << 3) | (1ULL << 4) | kNoExecute;
    invalidate_if_active(kernel_address_space(), virtual_address);
    return true;
}


bool map_kernel_identity_page(u64 physical_address) {
    zenith::kernel::synchronization::LockGuard guard(vmm_lock);
    if(!ready || !valid_space_root(kernel_root) ||
       (physical_address & kPageMask) || physical_address>=1024*1024) return false;
    const u64 virtual_address=physical_address;
    const u64 pml4_index=(virtual_address>>39)&0x1FF;
    if(pml4_index!=0) return false;
    u64* pml4=table(kernel_root);
    if(!pml4) return false;
    u64* pdpt=nullptr;
    u64* pd=nullptr;
    u64* pt=nullptr;
    const u64 i3=(virtual_address>>30)&0x1FF;
    const u64 i2=(virtual_address>>21)&0x1FF;
    const u64 i1=(virtual_address>>12)&0x1FF;
    if(!ensure_child(pml4,pml4_index,false,pdpt) ||
       !ensure_child(pdpt,i3,false,pd) ||
       !ensure_child(pd,i2,false,pt)) return false;
    if(pt[i1]&kPresent) return (pt[i1]&kTableAddressMask)==physical_address &&
        (pt[i1]&kWritable) && !(pt[i1]&kNoExecute);
    pt[i1]=(physical_address&kTableAddressMask)|kPresent|kWritable;
    invalidate_if_active(kernel_address_space(),virtual_address);
    return true;
}

bool unmap_kernel_mmio_page(u64 virtual_address, u64* old_physical_address) {
    zenith::kernel::synchronization::LockGuard guard(vmm_lock);
    if (!ready || !valid_space_root(kernel_root) ||
        !is_canonical(virtual_address) || (virtual_address & kPageMask)) return false;
    const u64 pml4_index = (virtual_address >> 39) & 0x1FF;
    if (pml4_index != kKernelMmioPml4Index) return false;
    u64* leaf = nullptr;
    if (!find_leaf(kernel_address_space(), virtual_address, &leaf) ||
        !(*leaf & kPresent)) return false;
    const u64 old = *leaf & kTableAddressMask;
    *leaf = 0;
    if (old_physical_address) *old_physical_address = old;
    invalidate_if_active(kernel_address_space(), virtual_address);
    return true;
}

bool unmap_page(const AddressSpace& space, u64 virtual_address,
                u64* old_physical_address) {
    zenith::kernel::synchronization::LockGuard guard(vmm_lock);
    if (!ready || !valid_space_root(space.root_physical) ||
        !is_canonical(virtual_address) ||
        (virtual_address & kPageMask) ||
        !valid_user_virtual(virtual_address)) return false;

    u64* leaf = nullptr;
    if (!find_leaf(space, virtual_address, &leaf) || !(*leaf & kPresent)) return false;
    const u64 old = *leaf & kTableAddressMask;
    *leaf = 0;
    if (old_physical_address) *old_physical_address = old;
    invalidate_if_active(space, virtual_address);
    return true;
}

bool protect_page(const AddressSpace& space, u64 virtual_address,
                  PagePermissions permissions) {
    zenith::kernel::synchronization::LockGuard guard(vmm_lock);
    if (!ready || !valid_space_root(space.root_physical) ||
        !valid_user_virtual(virtual_address) ||
        (virtual_address & kPageMask) || !valid_permissions(permissions)) return false;

    const u64 i4 = (virtual_address >> 39) & 0x1FF;
    const u64 i3 = (virtual_address >> 30) & 0x1FF;
    const u64 i2 = (virtual_address >> 21) & 0x1FF;
    const u64 i1 = (virtual_address >> 12) & 0x1FF;
    auto* pml4 = table(space.root_physical);
    if (!pml4 || !(pml4[i4] & kPresent)) return false;
    auto* pdpt = table(pml4[i4] & kTableAddressMask);
    if (!pdpt || !(pdpt[i3] & kPresent) || (pdpt[i3] & kPageSizeBit)) return false;
    auto* pd = table(pdpt[i3] & kTableAddressMask);
    if (!pd || !(pd[i2] & kPresent) || (pd[i2] & kPageSizeBit)) return false;
    auto* pt = table(pd[i2] & kTableAddressMask);
    if (!pt || !(pt[i1] & kPresent)) return false;

    // User access requires the U/S bit at every paging level.
    if (permissions.user) {
        pml4[i4] |= kUser;
        pdpt[i3] |= kUser;
        pd[i2] |= kUser;
    }

    u64* leaf = &pt[i1];
    u64 entry = *leaf & kTableAddressMask;
    entry |= kPresent;
    if (permissions.writable) entry |= kWritable;
    if (permissions.user) entry |= kUser;
    if (!permissions.executable) entry |= kNoExecute;
    *leaf = entry;
    invalidate_if_active(space, virtual_address);
    return true;
}

bool translate(const AddressSpace& space, u64 virtual_address,
               u64* physical_address, PagePermissions* permissions) {
    zenith::kernel::synchronization::LockGuard guard(vmm_lock);
    if (!ready || !valid_space_root(space.root_physical) ||
        !physical_address || !is_canonical(virtual_address)) return false;
    const u64 i4 = (virtual_address >> 39) & 0x1FF;
    const u64 i3 = (virtual_address >> 30) & 0x1FF;
    const u64 i2 = (virtual_address >> 21) & 0x1FF;
    const u64 i1 = (virtual_address >> 12) & 0x1FF;
    auto* pml4 = table(space.root_physical);
    if (!pml4) return false;

    const u64 e4 = pml4[i4];
    if (!(e4 & kPresent)) return false;
    auto* pdpt = table(e4 & kTableAddressMask);
    if (!pdpt) return false;
    const u64 e3 = pdpt[i3];
    if (!(e3 & kPresent)) return false;

    u64 leaf = 0;
    u64 page_offset = virtual_address & kPageMask;
    bool effective_writable = (e4 & kWritable) && (e3 & kWritable);
    bool effective_user = (e4 & kUser) && (e3 & kUser);
    bool effective_nx = (e4 & kNoExecute) || (e3 & kNoExecute);
    if (e3 & kPageSizeBit) {
        leaf = e3;
        page_offset = virtual_address & ((1ULL << 30) - 1);
        *physical_address = (leaf & 0x000FFFFFC0000000ULL) | page_offset;
    } else {
        auto* pd = table(e3 & kTableAddressMask);
        if (!pd) return false;
        const u64 e2 = pd[i2];
        if (!(e2 & kPresent)) return false;
        effective_writable = effective_writable && (e2 & kWritable);
        effective_user = effective_user && (e2 & kUser);
        effective_nx = effective_nx || (e2 & kNoExecute);
        if (e2 & kPageSizeBit) {
            leaf = e2;
            page_offset = virtual_address & ((1ULL << 21) - 1);
            *physical_address = (leaf & 0x000FFFFFFFE00000ULL) | page_offset;
        } else {
            auto* pt = table(e2 & kTableAddressMask);
            if (!pt) return false;
            leaf = pt[i1];
            if (!(leaf & kPresent)) return false;
            effective_writable = effective_writable && (leaf & kWritable);
            effective_user = effective_user && (leaf & kUser);
            effective_nx = effective_nx || (leaf & kNoExecute);
            *physical_address = (leaf & kTableAddressMask) | page_offset;
        }
    }

    if (permissions) {
        permissions->writable = effective_writable;
        permissions->user = effective_user;
        permissions->executable = !effective_nx;
    }
    return true;
}

void record_page_fault(u64 address, u64 error_code) {
    page_fault_address = address;
    page_fault_error = error_code;
    ++page_fault_count;
}

PageFaultInfo last_page_fault() {
    return {page_fault_address, page_fault_error, page_fault_count};
}

}
