#include <zenith/process/process.hpp>
#include <zenith/network/interface.hpp>
#include <zenith/input/events.hpp>
#include <zenith/arch/x86_64/registers.hpp>
#include <zenith/process/elf.hpp>
#include <zenith/mm/physical.hpp>
#include <zenith/mm/virtual.hpp>
#include <zenith/kernel/scheduler.hpp>
#include <zenith/security/security.hpp>
namespace zenith::process {
namespace {
constexpr u64 kUserStackTop = 0x0000008004000000ULL;
constexpr u32 kUserStackPages = 16;
// NML native surfaces need a few MiB for ARGB32 pixels and their staging buffer.
constexpr u32 kMaximumOwnedPages = 8192;
struct Record {
    Info info;
    mm::virtual_memory::AddressSpace address_space;
    u64 entry;
    u64 stack_top;
    u64 virtual_pages[kMaximumOwnedPages];
    u64 physical_pages[kMaximumOwnedPages];
    u8 page_permissions[kMaximumOwnedPages];
    u32 page_count;
};
Record records[kMaximumProcesses]{};
u64 next_process_id = 1;
bool ready = false;
void debug_marker(const char* value) {
    while (*value) {
        const char character = *value++;
        asm volatile("outb %0,%1" :: "a"(character), "Nd"(static_cast<u16>(0xE9)));
    }
}
Record* find(u64 id) {
    for (auto& record : records)
        if (record.info.process_id == id && record.info.state != State::Unused) return &record;
    return nullptr;
}
Record* find_thread(u64 thread_id) {
    for (auto& record : records)
        if (record.info.thread_id == thread_id &&
            record.info.state != State::Unused && record.info.state != State::Reaped) return &record;
    return nullptr;
}
bool allocate_page(Record& record, u64 virtual_address, bool writable, bool executable) {
    if (record.page_count == kMaximumOwnedPages) return false;
    const u64 physical = mm::physical::allocate_frame();
    if (!physical) return false;
    // The current kernel direct-access contract covers the first 4 GiB only.
    if (physical >= 0x100000000ULL) { mm::physical::free_frame(physical); return false; }
    auto* bytes = reinterpret_cast<u8*>(physical);
    for (u64 i = 0; i < mm::physical::kPageSize; ++i) bytes[i] = 0;
    if (!mm::virtual_memory::map_page(record.address_space, virtual_address, physical,
            {writable, true, executable})) {
        mm::physical::free_frame(physical);
        return false;
    }
    record.virtual_pages[record.page_count] = virtual_address;
    record.physical_pages[record.page_count] = physical;
    record.page_permissions[record.page_count] = static_cast<u8>((writable?1U:0U)|(executable?2U:0U));
    ++record.page_count;
    return true;
}
bool copy_to_user_image(Record& record, u64 destination, const u8* source, u64 count) {
    u64 copied = 0;
    while (copied < count) {
        const u64 address = destination + copied;
        u64 physical = 0;
        if (!mm::virtual_memory::translate(record.address_space, address, &physical))
            return false;
        const u64 page_remaining = 4096ULL - (address & 4095ULL);
        const u64 chunk = (count - copied) < page_remaining
            ? count - copied : page_remaining;
        auto* target = reinterpret_cast<u8*>(physical);
        for (u64 i = 0; i < chunk; ++i) target[i] = source[copied + i];
        copied += chunk;
    }
    return true;
}
bool cleanup(Record& record) {
    if (!record.address_space.root_physical) return true;
    if (mm::virtual_memory::active_root_physical() == record.address_space.root_physical)
        return false;
    for (u32 i = 0; i < record.page_count; ++i) {
        u64 unmapped = 0;
        if (!mm::virtual_memory::unmap_page(record.address_space,
                record.virtual_pages[i], &unmapped) ||
            unmapped != record.physical_pages[i] ||
            !mm::physical::free_frame(unmapped)) return false;
    }
    record.page_count = 0;
    if (!mm::virtual_memory::destroy_address_space(&record.address_space)) return false;
    return true;
}
}
bool initialize() {
    if (ready || !security::is_initialized() ||
        !mm::virtual_memory::is_initialized()) return false;
    for (auto& record : records) record = {};
    next_process_id = 1;
    ready = true;
    return true;
}
bool is_initialized() { return ready; }
Status create(const void* image_data, u64 image_size, u64* process_id) {
    if (!ready) return Status::NotInitialized;
    if (!image_data || !image_size || !process_id) return Status::InvalidArgument;
    if (!kernel::scheduler::is_initialized()) return Status::SchedulerUnavailable;
    const bool trace_nml = image_size > 100000;
    if (trace_nml) debug_marker("NML_PROCESS_CREATE_BEGIN\n");
    elf::Image image{};
    if (!elf::parse(image_data, image_size, &image)) return Status::InvalidExecutable;
    if (trace_nml) debug_marker("NML_PROCESS_ELF_PARSED\n");
    Record* record = nullptr;
    for (auto& candidate : records)
        if (candidate.info.state == State::Unused || candidate.info.state == State::Reaped) {
            record = &candidate; break;
        }
    if (!record) return Status::OutOfResources;
    *record = {};
    const u64 pid = next_process_id++;
    const u64 principal = 100 + pid;
    if (security::create_principal(security::kKernelPrincipal, principal, principal,
            security::PrivilegeLevel::User, 0) != security::Status::Success)
        return Status::OutOfResources;
    if (!mm::virtual_memory::create_address_space(&record->address_space)) {
        security::destroy_principal(security::kKernelPrincipal, principal);
        return Status::OutOfResources;
    }
    if (trace_nml) debug_marker("NML_PROCESS_ADDRESS_SPACE_READY\n");
    const auto* bytes = static_cast<const u8*>(image_data);
    for (u32 i = 0; i < image.segment_count; ++i) {
        const auto& segment = image.segments[i];
        const u64 end = segment.virtual_address + segment.memory_size;
        const u64 first_page = segment.virtual_address & ~4095ULL;
        const u64 last_page = (end + 4095ULL) & ~4095ULL;
        for (u64 page = first_page; page < last_page; page += 4096) {
            if (!allocate_page(*record, page,
                    (segment.flags & elf::kFlagWrite) != 0,
                    (segment.flags & elf::kFlagExecute) != 0)) {
                cleanup(*record);
                security::destroy_principal(security::kKernelPrincipal, principal);
                return Status::MappingFailed;
            }
            if (trace_nml && (record->page_count & 511U) == 0)
                debug_marker("NML_PROCESS_MAPPED_512_PAGES\n");
        }
        if (trace_nml) debug_marker("NML_PROCESS_SEGMENT_MAPPED\n");
        if (!copy_to_user_image(*record, segment.virtual_address,
                bytes + segment.offset, segment.file_size)) {
            cleanup(*record);
            security::destroy_principal(security::kKernelPrincipal, principal);
            return Status::MappingFailed;
        }
    }
    if (trace_nml) debug_marker("NML_PROCESS_SEGMENTS_READY\n");
    for (u32 i = 0; i < kUserStackPages; ++i) {
        const u64 page = kUserStackTop - (static_cast<u64>(i) + 1) * 4096;
        if (!allocate_page(*record, page, true, false)) {
            cleanup(*record);
            security::destroy_principal(security::kKernelPrincipal, principal);
            return Status::MappingFailed;
        }
    }
    if (trace_nml) debug_marker("NML_PROCESS_STACK_READY\n");
    const u64 thread = kernel::scheduler::create_user_thread(
        image.entry, kUserStackTop, record->address_space.root_physical);
    if (!thread) {
        cleanup(*record);
        security::destroy_principal(security::kKernelPrincipal, principal);
        return Status::OutOfResources;
    }
    if (trace_nml) debug_marker("NML_PROCESS_THREAD_READY\n");
    record->entry = image.entry;
    record->stack_top = kUserStackTop;
    record->info = {pid, thread, principal, State::Ready, 0, 0, 0};
    *process_id = pid;
    return Status::Success;
}
bool get_info(u64 id, Info* output) {
    if (!ready || !output) return false;
    Record* record = find(id);
    if (!record) return false;
    *output = record->info;
    return true;
}
u64 current_process_id() {
    if (!ready || !kernel::scheduler::is_initialized()) return 0;
    Record* record = find_thread(kernel::scheduler::current_thread().id);
    if (!record) return 0;
    security::Principal principal{};
    if (!security::get_principal(record->info.principal_id, &principal) ||
        principal.privilege != security::PrivilegeLevel::User || principal.capabilities != 0)
        return 0;
    record->info.state = State::Running;
    return record->info.process_id;
}
u64 current_principal_id() {
    if (!ready || !kernel::scheduler::is_initialized()) return 0;
    Record* record = find_thread(kernel::scheduler::current_thread().id);
    return record ? record->info.principal_id : 0;
}
bool validate_user_buffer(u64 process_id,u64 address,u64 size,bool writable) {
    if(!ready||!process_id||size>65536U||address>=0x0000800000000000ULL||
       size>0x0000800000000000ULL-address) return false;
    Record* record=find(process_id);
    if(!record||record->info.state==State::Exited||record->info.state==State::Faulted||
       record->info.state==State::Reaped) return false;
    u64 checked=0;
    while(checked<size) {
        const u64 current=address+checked;
        u64 physical=0;
        mm::virtual_memory::PagePermissions permissions{};
        if(!mm::virtual_memory::translate(record->address_space,current,&physical,&permissions) ||
           !permissions.user || (writable&&!permissions.writable)) return false;
        const u64 offset=current&4095ULL;
        const u64 chunk=(size-checked)<(4096U-offset)?(size-checked):(4096U-offset);
        checked+=chunk;
    }
    return true;
}
namespace {
bool copy_user_memory(u64 process_id,u64 user_address,void* kernel_buffer,u64 size,bool to_user) {
    if((!kernel_buffer&&size)||!validate_user_buffer(process_id,user_address,size,to_user)) return false;
    Record* record=find(process_id);
    if(!record) return false;
    auto* bytes=static_cast<u8*>(kernel_buffer);
    u64 copied=0;
    while(copied<size) {
        const u64 address=user_address+copied;
        u64 physical_address=0;
        mm::virtual_memory::PagePermissions permissions{};
        if(!mm::virtual_memory::translate(record->address_space,address,
                &physical_address,&permissions) || !permissions.user ||
           (to_user&&!permissions.writable)) return false;
        const u64 offset=address&4095ULL;
        const u64 chunk=(size-copied)<(4096U-offset)?(size-copied):(4096U-offset);
        auto* physical=reinterpret_cast<u8*>(physical_address);
        for(u64 i=0;i<chunk;++i) {
            if(to_user) physical[i]=bytes[copied+i];
            else bytes[copied+i]=physical[i];
        }
        copied+=chunk;
    }
    return true;
}
}
bool copy_from_user(u64 process_id,u64 source,void* destination,u64 size) {
    return copy_user_memory(process_id,source,destination,size,false);
}
bool copy_to_user(u64 process_id,u64 destination,const void* source,u64 size) {
    return copy_user_memory(process_id,destination,const_cast<void*>(source),size,true);
}
bool validate() {
    if (!ready) return false;
    for (u32 i = 0; i < kMaximumProcesses; ++i) {
        const auto& record = records[i];
        if (record.info.state == State::Unused || record.info.state == State::Reaped) continue;
        if (!record.info.process_id || !record.info.thread_id ||
            !record.info.principal_id || !record.address_space.root_physical ||
            record.page_count > kMaximumOwnedPages) return false;
        for (u32 j = i + 1; j < kMaximumProcesses; ++j)
            if (records[j].info.state != State::Unused &&
                records[j].info.state != State::Reaped &&
                records[j].info.process_id == record.info.process_id) return false;
    }
    return true;
}
bool reap_terminated() {
    if (!ready) return false;
    for (auto& record : records) {
        if (record.info.state != State::Exited && record.info.state != State::Faulted) continue;
        if (!cleanup(record)) return false;
        if (security::destroy_principal(security::kKernelPrincipal,
                record.info.principal_id) != security::Status::Success) return false;
        record.info.state = State::Reaped;
    }
    return true;
}
[[noreturn]] void exit_current(i64 status) {
    Record* record = find_thread(kernel::scheduler::current_thread().id);
    if (!record) zenith::arch::x86_64::halt_forever();
    (void)network::interface::close_process_sockets(record->info.process_id);
    input::events::clear_focus(record->info.process_id);
    record->info.state = State::Exited;
    record->info.exit_code = status;
    kernel::scheduler::exit_current();
}
[[noreturn]] void fault_current(u64 vector, u64, u64 address) {
    Record* record = find_thread(kernel::scheduler::current_thread().id);
    if (!record) zenith::arch::x86_64::halt_forever();
    (void)network::interface::close_process_sockets(record->info.process_id);
    input::events::clear_focus(record->info.process_id);
    record->info.state = State::Faulted;
    record->info.exit_code = -1;
    record->info.fault_vector = vector;
    record->info.fault_address = address;
    kernel::scheduler::exit_current();
}
extern "C" void zenith_process_on_thread_scheduled(u64 thread_id) {
    if (!ready) return;
    Record* record = find_thread(thread_id);
    if (record && record->info.state == State::Ready)
        record->info.state = State::Running;
}

extern "C" void zenith_process_on_thread_descheduled(u64 thread_id) {
    if (!ready) return;
    Record* record = find_thread(thread_id);
    if (record && record->info.state == State::Running)
        record->info.state = State::Ready;
}

}
