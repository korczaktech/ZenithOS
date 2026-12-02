#pragma once
#include <zenith/types.hpp>

namespace zenith::security {
inline constexpr u32 kMaximumPrincipals = 32;
inline constexpr u64 kKernelPrincipal = 1;
inline constexpr u64 kSystemPrincipal = 2;

enum class PrivilegeLevel : u8 { Kernel = 0, User = 3 };
enum Capability : u64 {
    ManageSecurity = 1ULL << 0, ManageProcesses = 1ULL << 1,
    ManageMemory = 1ULL << 2, ManageDevices = 1ULL << 3,
    ManageFilesystem = 1ULL << 4, SystemAdministration = 1ULL << 5
};
enum Right : u32 { Read = 1U, Write = 2U, Execute = 4U, Control = 8U };
enum class Status : u8 {
    Success, NotInitialized, InvalidArgument, NotFound, AlreadyExists,
    OutOfResources, PermissionDenied, Busy
};
struct Principal {
    u64 id;
    u64 group_id;
    PrivilegeLevel privilege;
    u64 capabilities;
    bool active;
};
struct SecurityDescriptor {
    u64 owner;
    u64 group;
    u32 owner_rights;
    u32 group_rights;
    u32 other_rights;
    u64 required_capabilities;
};
struct Statistics { u32 active_principals; u64 denied_accesses; u64 policy_checks; };

bool initialize();
bool is_initialized();
Status create_principal(u64 actor, u64 id, u64 group_id, PrivilegeLevel privilege, u64 capabilities);
Status destroy_principal(u64 actor, u64 id);
Status grant_capability(u64 actor, u64 target, u64 capability);
Status revoke_capability(u64 actor, u64 target, u64 capability);
bool get_principal(u64 id, Principal* out);
bool has_capability(u64 id, u64 capability);
bool check_access(u64 principal_id, const SecurityDescriptor& descriptor, u32 requested_rights);
bool validate_descriptor(const SecurityDescriptor& descriptor);
bool validate();
Statistics statistics();
}
