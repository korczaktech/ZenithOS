#include <zenith/mm/virtual.hpp>
#include <zenith/mm/physical.hpp>

#include <cstdio>
#include <cstdint>

using namespace zenith;
using namespace zenith::abi;
using namespace zenith::mm;
using namespace zenith::mm::virtual_memory;

namespace {
constexpr u64 kPhysicalBase = 0x00100000;
alignas(4096) u8 page_memory[8 * 1024 * 1024];
int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

void* resolve_physical(u64 address) {
    if (address < kPhysicalBase ||
        address >= kPhysicalBase + sizeof(page_memory) ||
        (address & 0xFFF)) return nullptr;
    return page_memory + (address - kPhysicalBase);
}
}

namespace zenith::mm::virtual_memory {
u64 zenith_vmm_test_active_root = 0;
}

int main() {
    MemoryMapEntry map[] = {
        {kPhysicalBase, sizeof(page_memory), MemoryType::Usable, 0, 0}
    };
    KernelSegment segments[] = {
        {0xFFFFFFFF80000000ULL, 0x00500000, 0x00002000, 5, 4096}
    };
    BootInfo boot{};
    boot.magic = kBootInfoMagic;
    boot.version_major = kBootInfoMajor;
    boot.header_size = sizeof(BootInfo);
    boot.total_size = sizeof(BootInfo);
    boot.memory_map_address = reinterpret_cast<u64>(map);
    boot.memory_map_count = 1;
    boot.memory_map_entry_size = sizeof(MemoryMapEntry);
    boot.kernel_segments_address = reinterpret_cast<u64>(segments);
    boot.kernel_segment_count = 1;

    check(physical::initialize(&boot), "initializes PMM for VMM tests");
    const u64 boot_root = physical::allocate_frame();
    check(boot_root != 0, "allocates synthetic boot PML4");
    auto* boot_pml4 = static_cast<u64*>(resolve_physical(boot_root));
    for (u64 i = 0; i < 512; ++i) boot_pml4[i] = 0;
    // A fake higher-half kernel mapping is inherited by all address spaces.
    boot_pml4[511] = 0x12345003ULL;
    virtual_memory::zenith_vmm_test_active_root = boot_root;

    check(virtual_memory::initialize(boot_root, resolve_physical),
          "initializes VMM from the boot page-table root");
    check(!virtual_memory::initialize(boot_root, resolve_physical),
          "rejects repeated VMM initialization");
    check(virtual_memory::is_canonical(0x00007FFFFFFFFFFFULL),
          "accepts the highest canonical lower-half address");
    check(!virtual_memory::is_canonical(0x0000800000000000ULL),
          "rejects a noncanonical lower-half gap address");
    check(virtual_memory::is_canonical(0xFFFF800000000000ULL),
          "accepts the first canonical upper-half address");
    check(!virtual_memory::is_user_address(0xFFFF800000000000ULL),
          "rejects upper-half addresses as user pointers");

    virtual_memory::AddressSpace first{};
    virtual_memory::AddressSpace second{};
    check(virtual_memory::create_address_space(&first),
          "creates a process address space");
    check(virtual_memory::create_address_space(&second),
          "creates a second isolated address space");
    check(first.root_physical != second.root_physical,
          "assigns independent PML4 roots");
    auto* first_root = static_cast<u64*>(resolve_physical(first.root_physical));
    check(first_root[0] == boot_pml4[0], "inherits the supervisor identity map");
    check(first_root[511] == boot_pml4[511], "inherits the shared kernel mapping");
    check((first_root[510] & kPhysicalAddressMask) == first.root_physical,
          "installs a recursive PML4 mapping");

    const u64 frame = physical::allocate_frame();
    check(frame != 0, "allocates a data frame");
    constexpr u64 user_va = 0x0000008000000000ULL;
    const u64 free_candidate = physical::allocate_frame();
    check(free_candidate != 0 && physical::free_frame(free_candidate),
          "prepares a free physical frame");
    check(!virtual_memory::map_page(first, user_va + 8192, free_candidate,
                                    PagePermissions{true, true, false}),
          "rejects mapping a frame that is currently free");
    check(!virtual_memory::map_page(first, user_va + 8192, first.root_physical,
                                    PagePermissions{true, true, false}),
          "rejects exposing a page-table frame to user space");
    const PagePermissions rw_user_nx{true, true, false};
    check(virtual_memory::map_page(first, user_va, frame, rw_user_nx),
          "maps a writable user page");
    u64 translated = 0;
    PagePermissions actual{};
    check(virtual_memory::translate(first, user_va + 0x123, &translated, &actual),
          "translates a mapped virtual address");
    check(translated == frame + 0x123, "preserves the page offset in translation");
    check(actual.writable && actual.user && !actual.executable,
          "reports effective user/write/NX permissions");
    check(!virtual_memory::translate(second, user_va, &translated),
          "does not expose mappings to another address space");
    check(!virtual_memory::map_page(first, user_va, frame, rw_user_nx),
          "rejects duplicate virtual mappings");
    check(!virtual_memory::map_page(first, user_va + 1, frame, rw_user_nx),
          "rejects unaligned virtual addresses");
    check(!virtual_memory::map_page(first, user_va + 4096, frame + 1, rw_user_nx),
          "rejects unaligned physical addresses");
    check(!virtual_memory::map_page(first, 0x0000800000000000ULL, frame, rw_user_nx),
          "rejects noncanonical virtual addresses");
    check(!virtual_memory::map_page(first, user_va + 4096, frame,
                                    PagePermissions{true, true, true}),
          "enforces W^X");
    check(!virtual_memory::map_page(first, 0x1000, frame, rw_user_nx),
          "does not replace the low identity map");

    check(virtual_memory::protect_page(first, user_va,
                                       PagePermissions{false, true, false}),
          "changes page permissions to read-only");
    check(virtual_memory::translate(first, user_va, &translated, &actual),
          "translates a protected page");
    check(!actual.writable && actual.user && !actual.executable,
          "reports read-only NX permissions");
    check(!virtual_memory::protect_page(first, user_va,
                                        PagePermissions{true, true, true}),
          "rejects writable executable protection");

    constexpr u64 supervisor_va = 0x0000010000000000ULL;
    check(virtual_memory::map_page(first, supervisor_va, frame,
                                   PagePermissions{true, false, false}),
          "maps a supervisor-only page in the user virtual region");
    check(virtual_memory::protect_page(first, supervisor_va,
                                       PagePermissions{false, true, false}),
          "promotes page-table U/S permissions when granting user access");
    check(virtual_memory::translate(first, supervisor_va, &translated, &actual) &&
          actual.user && !actual.writable && !actual.executable,
          "reports effective user permission after protection change");
    check(virtual_memory::unmap_page(first, supervisor_va),
          "unmaps the permission-transition test page");

    check(virtual_memory::activate_address_space(first),
          "activates the first address space");
    check(virtual_memory::active_root_physical() == first.root_physical,
          "updates the active CR3 abstraction");
    check(!virtual_memory::destroy_address_space(&first),
          "rejects destroying the active address space");
    check(virtual_memory::activate_address_space(virtual_memory::kernel_address_space()),
          "switches back to the kernel address space");

    u64 unmapped = 0;
    check(virtual_memory::unmap_page(first, user_va, &unmapped),
          "unmaps a user page");
    check(unmapped == frame, "returns the original physical frame");
    check(!virtual_memory::translate(first, user_va, &translated),
          "does not translate an unmapped page");
    check(!virtual_memory::unmap_page(first, user_va),
          "rejects a second unmap");
    check(physical::free_frame(frame), "releases the mapped data frame");

    check(virtual_memory::destroy_address_space(&first),
          "destroys the first inactive address space");
    check(first.root_physical == 0, "invalidates the destroyed address-space handle");
    check(virtual_memory::destroy_address_space(&second),
          "destroys the second address space");
    check(!virtual_memory::destroy_address_space(&second),
          "rejects a second destruction");
    check(physical::free_frame(boot_root), "releases the synthetic boot root");
    check(virtual_memory::last_page_fault().count == 0,
          "starts with an empty page-fault diagnostic record");
    virtual_memory::record_page_fault(0xDEADBEEF, 0x05);
    const auto fault = virtual_memory::last_page_fault();
    check(fault.address == 0xDEADBEEF && fault.error_code == 0x05 && fault.count == 1,
          "records page-fault address and error code");

    if (failures != 0) return 1;
    std::puts("PASS: virtual memory manager tests");
    return 0;
}
