#pragma once
#include <zenith/types.hpp>
namespace zenith::process {
inline constexpr u32 kMaximumProcesses = 8;
enum class State : u8 { Unused, Ready, Running, Exited, Faulted, Reaped };
enum class Status : u8 { Success, NotInitialized, InvalidArgument, InvalidExecutable, OutOfResources, PermissionDenied, MappingFailed, SchedulerUnavailable, NotFound, CleanupFailed };
struct Info { u64 process_id; u64 thread_id; u64 principal_id; State state; i64 exit_code; u64 fault_vector; u64 fault_address; };
bool initialize();
bool is_initialized();
Status create(const void* elf_image, u64 image_size, u64* process_id);
bool get_info(u64 process_id, Info* output);
u64 current_process_id();
u64 current_principal_id();
bool validate_user_buffer(u64 process_id,u64 address,u64 size,bool writable);
bool copy_from_user(u64 process_id,u64 source,void* destination,u64 size);
bool copy_to_user(u64 process_id,u64 destination,const void* source,u64 size);
bool validate();
bool reap_terminated();
[[noreturn]] void exit_current(i64 status);
[[noreturn]] void fault_current(u64 vector, u64 error_code, u64 address);
}
