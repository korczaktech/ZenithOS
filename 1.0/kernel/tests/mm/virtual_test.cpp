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

    const u64 identity_pdpt_physical = physical::allocate_frame();
    const u64 identity_pd_physical = physical::allocate_frame();
    auto* identity_pdpt = static_cast<u64*>(resolve_physical(identity_pdpt_physical));
    auto* identity_pd = static_cast<u64*>(resolve_physical(identity_pd_physical));
    check(identity_pdpt_physical && identity_pd_physical && identity_pdpt && identity_pd,
          "allocates synthetic identity-map tables");
    if (!identity_pdpt_physical || !identity_pd_physical || !identity_pdpt || !identity_pd)
        return 1;
    for (u64 i = 0; i < 512; ++i) {
        identity_pdpt[i] = 0;
        identity_pd[i] = 0;
    }
    identity_pd[0] = 0x83ULL; // Initial 2 MiB identity mapping.
    identity_pdpt[0] = identity_pd_physical | 0x03ULL;
    boot_pml4[0] = identity_pdpt_physical | 0x03ULL;

    // A fake higher-half kernel mapping is inherited by all address spaces.
    boot_pml4[511] = 0x12345003ULL;

    const u64 huge_pdpt_physical = physical::allocate_frame();
    const u64 huge_pd_physical = physical::allocate_frame();
    auto* huge_pdpt = static_cast<u64*>(resolve_physical(huge_pdpt_physical));
    auto* huge_pd = static_cast<u64*>(resolve_physical(huge_pd_physical));
    check(huge_pdpt_physical && huge_pd_physical && huge_pdpt && huge_pd,
          "allocates synthetic huge-page tables");
    if (!huge_pdpt_physical || !huge_pd_physical || !huge_pdpt || !huge_pd) return 1;
    for (u64 i = 0; i < 512; ++i) {
        huge_pdpt[i] = 0;
        huge_pd[i] = 0;
    }
    constexpr u64 present_rw_ps_nx = 0x83ULL | (1ULL << 63);
    huge_pdpt[0] = 0x40000000ULL | present_rw_ps_nx;
    huge_pdpt[1] = huge_pd_physical | 0x03ULL;
    huge_pd[0] = 0x00200000ULL | present_rw_ps_nx;
    boot_pml4[3] = huge_pdpt_physical | 0x03ULL;

    virtual_memory::zenith_vmm_test_active_root = boot_root;

    check(virtual_memory::initialize(boot_root, resolve_physical),
          "initializes VMM from the boot page-table root");
    check(!virtual_memory::initialize(boot_root, resolve_physical),
          "rejects repeated VMM initialization");
    u64 null_translation = 0;
    PagePermissions null_permissions{};
    check(!virtual_memory::translate(virtual_memory::kernel_address_space(),
                                     0, &null_translation),
          "keeps the null page unmapped");
    check(!virtual_memory::translate(virtual_memory::kernel_address_space(),
                                     0xF000, &null_translation),
          "keeps the first 64 KiB unmapped");
    check(virtual_memory::translate(virtual_memory::kernel_address_space(),
                                    0x10000, &null_translation, &null_permissions) &&
          null_translation == 0x10000 && !null_permissions.user &&
          !null_permissions.executable,
          "preserves supervisor identity mapping immediately above the null guard");
    check(virtual_memory::is_canonical(0x00007FFFFFFFFFFFULL),
          "accepts the highest canonical lower-half address");
    check(!virtual_memory::is_canonical(0x0000800000000000ULL),
          "rejects a noncanonical lower-half gap address");
    check(virtual_memory::is_canonical(0xFFFF800000000000ULL),
          "accepts the first canonical upper-half address");
    check(!virtual_memory::is_user_address(0xFFFF800000000000ULL),
          "rejects upper-half addresses as user pointers");

    constexpr u64 mmio_virtual = 0xFFFFC00000000000ULL;
    constexpr u64 mmio_physical = 0x000000C000000000ULL;
    check(virtual_memory::map_kernel_mmio_page(mmio_virtual, mmio_physical),
          "maps high physical MMIO into the supervisor virtual range");
    u64 mmio_translation = 0;
    PagePermissions mmio_permissions{};
    check(virtual_memory::translate(virtual_memory::kernel_address_space(),
                                    mmio_virtual + 0x345, &mmio_translation,
                                    &mmio_permissions),
          "translates high physical MMIO mapping");
    check(mmio_translation == mmio_physical + 0x345 &&
          mmio_permissions.writable && !mmio_permissions.user &&
          !mmio_permissions.executable,
          "MMIO mapping preserves offset and supervisor NX permissions");
    check(virtual_memory::unmap_kernel_mmio_page(mmio_virtual, &mmio_translation) &&
          mmio_translation == mmio_physical,
          "unmaps high physical MMIO mapping");
    check(!virtual_memory::translate(virtual_memory::kernel_address_space(),
                                     mmio_virtual, &mmio_translation),
          "does not translate an unmapped MMIO page");
    check(virtual_memory::map_kernel_mmio_page(mmio_virtual, mmio_physical),
          "remaps MMIO page for address-space sharing test");
    AddressSpace mmio_space{};
    check(virtual_memory::create_address_space(&mmio_space),
          "creates address space with shared kernel MMIO mappings");
    check(virtual_memory::translate(mmio_space, mmio_virtual + 0x345, &mmio_translation) &&
          mmio_translation == mmio_physical + 0x345,
          "shares supervisor MMIO mapping with user address spaces");
    check(virtual_memory::destroy_address_space(&mmio_space),
          "destroys address space without freeing shared MMIO tables");
    check(virtual_memory::unmap_kernel_mmio_page(mmio_virtual),
          "unmaps shared MMIO page after address-space test");

    u64 huge_translation = 0;
    PagePermissions huge_permissions{};
    constexpr u64 huge_1g_va = (3ULL << 39) + 0x01234567ULL;
    check(virtual_memory::translate(virtual_memory::kernel_address_space(),
                                    huge_1g_va, &huge_translation, &huge_permissions),
          "translates an inherited 1 GiB page");
    check(huge_translation == 0x40000000ULL + 0x01234567ULL &&
          huge_permissions.writable && !huge_permissions.user &&
          !huge_permissions.executable,
          "preserves 1 GiB page offset and effective permissions");
    constexpr u64 huge_2m_va = (3ULL << 39) + (1ULL << 30) + 0x1234ULL;
    check(virtual_memory::translate(virtual_memory::kernel_address_space(),
                                    huge_2m_va, &huge_translation, &huge_permissions),
          "translates an inherited 2 MiB page");
    check(huge_translation == 0x00200000ULL + 0x1234ULL &&
          huge_permissions.writable && !huge_permissions.user &&
          !huge_permissions.executable,
          "preserves 2 MiB page offset and effective permissions");
    check(!virtual_memory::protect_page(virtual_memory::kernel_address_space(),
                                        huge_2m_va, PagePermissions{false, false, false}),
          "does not treat a huge page as a 4 KiB leaf");
    check(!virtual_memory::unmap_page(virtual_memory::kernel_address_space(), huge_2m_va),
          "does not unmap a huge page through the 4 KiB API");

    virtual_memory::AddressSpace first{};
    virtual_memory::AddressSpace second{};
    check(virtual_memory::create_address_space(&first),
          "creates a process address space");
    check(virtual_memory::create_address_space(&second),
          "creates a second isolated address space");
    check(first.root_physical != second.root_physical,
          "assigns independent PML4 roots");
    const u64 forged_root = physical::allocate_frame();
    auto* forged_entries = static_cast<u64*>(resolve_physical(forged_root));
    if (forged_entries) {
        for (u64 i = 0; i < 512; ++i) forged_entries[i] = 0;
        forged_entries[510] = forged_root | 0x03ULL;
    }
    check(forged_root && forged_entries &&
          !virtual_memory::activate_address_space({forged_root}),
          "rejects a self-referential root not owned by the VMM");
    if (forged_root) check(physical::free_frame(forged_root), "releases forged root test frame");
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
    check(!virtual_memory::map_page(first, 0xFFFFFFFF80000000ULL, frame,
                                    PagePermissions{false, false, false}),
          "does not modify the shared higher-half kernel mapping");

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

    const u64 rollback_data_frame = physical::allocate_frame();
    check(rollback_data_frame != 0, "allocates a data frame for rollback test");
    const u64 free_before_pressure = physical::statistics().free_frames;
    u64 pressure_frames[2048]{};
    u64 pressure_count = 0;
    while (pressure_count + 1 < free_before_pressure && pressure_count < 2048) {
        const u64 address = physical::allocate_frame();
        if (!address) break;
        pressure_frames[pressure_count++] = address;
    }
    check(physical::statistics().free_frames == 1,
          "leaves one frame to force a partial page-table allocation failure");
    constexpr u64 rollback_va = 0x0000020000000000ULL;
    check(!virtual_memory::map_page(virtual_memory::kernel_address_space(), rollback_va,
                                    rollback_data_frame, PagePermissions{true, true, false}),
          "fails a mapping when intermediate page-table allocation runs out of memory");
    check(physical::statistics().free_frames == 1,
          "rolls back newly allocated intermediate tables after failure");
    u64 rollback_translation = 0;
    check(!virtual_memory::translate(virtual_memory::kernel_address_space(), rollback_va,
                                    &rollback_translation),
          "does not leave a partial mapping after allocation failure");
    while (pressure_count) {
        --pressure_count;
        check(physical::free_frame(pressure_frames[pressure_count]),
              "releases memory-pressure frame after rollback test");
    }
    check(physical::free_frame(rollback_data_frame), "releases rollback test data frame");
    check(physical::statistics().free_frames == free_before_pressure + 1,
          "restores PMM accounting after VMM rollback test");
    check(physical::free_frame(boot_root), "releases the synthetic boot root");
    boot_pml4[3] = 0;
    check(physical::free_frame(huge_pd_physical), "releases synthetic 2 MiB page table");
    check(physical::free_frame(huge_pdpt_physical), "releases synthetic 1 GiB page table");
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
