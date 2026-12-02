#include <zenith/security/security.hpp>
#include <zenith/kernel/spinlock.hpp>

namespace zenith::security {
namespace {
Principal principals[kMaximumPrincipals]{};
kernel::synchronization::Spinlock lock;
bool ready = false;
u64 denied = 0;
u64 checks = 0;

i32 find(u64 id) {
    for (u32 i = 0; i < kMaximumPrincipals; ++i)
        if (principals[i].active && principals[i].id == id) return static_cast<i32>(i);
    return -1;
}
bool valid_capability(u64 value) {
    constexpr u64 all = ManageSecurity | ManageProcesses | ManageMemory |
                        ManageDevices | ManageFilesystem | SystemAdministration;
    return value && !(value & ~all) && ((value & (value - 1)) == 0);
}
bool valid_capabilities(u64 value) {
    constexpr u64 all = ManageSecurity | ManageProcesses | ManageMemory |
                        ManageDevices | ManageFilesystem | SystemAdministration;
    return (value & ~all) == 0;
}
bool actor_is_kernel(u64 actor) {
    const i32 index = find(actor);
    return index >= 0 && principals[index].privilege == PrivilegeLevel::Kernel;
}
bool actor_can_manage(u64 actor) {
    const i32 index = find(actor);
    return index >= 0 && (principals[index].privilege == PrivilegeLevel::Kernel ||
                          (principals[index].capabilities & ManageSecurity));
}
}

bool initialize() {
    kernel::synchronization::LockGuard guard(lock);
    if (ready) return false;
    for (auto& principal : principals) principal = {};
    principals[0] = {kKernelPrincipal, 0, PrivilegeLevel::Kernel,
        ManageSecurity | ManageProcesses | ManageMemory | ManageDevices |
        ManageFilesystem | SystemAdministration, true};
    principals[1] = {kSystemPrincipal, 0, PrivilegeLevel::Kernel,
        ManageProcesses | ManageMemory | ManageDevices | ManageFilesystem, true};
    denied = 0;
    checks = 0;
    ready = true;
    return true;
}

bool is_initialized() { return ready; }

Status create_principal(u64 actor, u64 id, u64 group_id,
                        PrivilegeLevel privilege, u64 capabilities) {
    kernel::synchronization::LockGuard guard(lock);
    if (!ready) return Status::NotInitialized;
    if (!id || id == kKernelPrincipal || !valid_capabilities(capabilities) ||
        (privilege != PrivilegeLevel::Kernel && privilege != PrivilegeLevel::User))
        return Status::InvalidArgument;
    if (!actor_can_manage(actor) ||
        (privilege == PrivilegeLevel::Kernel && !actor_is_kernel(actor)))
        return Status::PermissionDenied;
    if (find(id) >= 0) return Status::AlreadyExists;
    for (u32 i = 0; i < kMaximumPrincipals; ++i) {
        if (!principals[i].active) {
            principals[i] = {id, group_id, privilege, capabilities, true};
            return Status::Success;
        }
    }
    return Status::OutOfResources;
}

Status destroy_principal(u64 actor, u64 id) {
    kernel::synchronization::LockGuard guard(lock);
    if (!ready) return Status::NotInitialized;
    if (!actor_can_manage(actor)) return Status::PermissionDenied;
    if (id == kKernelPrincipal || id == kSystemPrincipal) return Status::PermissionDenied;
    const i32 index = find(id);
    if (index < 0) return Status::NotFound;
    principals[index] = {};
    return Status::Success;
}

Status grant_capability(u64 actor, u64 target, u64 capability) {
    kernel::synchronization::LockGuard guard(lock);
    if (!ready) return Status::NotInitialized;
    if (!valid_capability(capability)) return Status::InvalidArgument;
    if (!actor_can_manage(actor) ||
        ((capability == ManageSecurity || capability == SystemAdministration) &&
         !actor_is_kernel(actor))) return Status::PermissionDenied;
    const i32 index = find(target);
    if (index < 0) return Status::NotFound;
    principals[index].capabilities |= capability;
    return Status::Success;
}

Status revoke_capability(u64 actor, u64 target, u64 capability) {
    kernel::synchronization::LockGuard guard(lock);
    if (!ready) return Status::NotInitialized;
    if (!valid_capability(capability)) return Status::InvalidArgument;
    if (!actor_can_manage(actor)) return Status::PermissionDenied;
    if (target == kKernelPrincipal) return Status::PermissionDenied;
    const i32 index = find(target);
    if (index < 0) return Status::NotFound;
    principals[index].capabilities &= ~capability;
    return Status::Success;
}

bool get_principal(u64 id, Principal* out) {
    if (!out) return false;
    kernel::synchronization::LockGuard guard(lock);
    if (!ready) return false;
    const i32 index = find(id);
    if (index < 0) return false;
    *out = principals[index];
    return true;
}

bool has_capability(u64 id, u64 capability) {
    kernel::synchronization::LockGuard guard(lock);
    if (!ready || !capability) return false;
    const i32 index = find(id);
    return index >= 0 && (principals[index].capabilities & capability) == capability;
}

bool validate_descriptor(const SecurityDescriptor& descriptor) {
    constexpr u32 rights = Read | Write | Execute | Control;
    constexpr u64 capabilities = ManageSecurity | ManageProcesses | ManageMemory |
                                 ManageDevices | ManageFilesystem | SystemAdministration;
    if ((descriptor.owner_rights | descriptor.group_rights |
         descriptor.other_rights) & ~rights) return false;
    if (descriptor.required_capabilities & ~capabilities) return false;
    if ((descriptor.owner_rights & Write) && (descriptor.owner_rights & Execute)) return false;
    if ((descriptor.group_rights & Write) && (descriptor.group_rights & Execute)) return false;
    if ((descriptor.other_rights & Write) && (descriptor.other_rights & Execute)) return false;
    return descriptor.owner != 0;
}

bool check_access(u64 id, const SecurityDescriptor& descriptor, u32 requested) {
    kernel::synchronization::LockGuard guard(lock);
    if (!ready || !requested || (requested & ~(Read | Write | Execute | Control)) ||
        !validate_descriptor(descriptor)) return false;
    ++checks;
    const i32 index = find(id);
    if (index < 0) {
        ++denied;
        return false;
    }
    const Principal& principal = principals[index];
    if (principal.privilege == PrivilegeLevel::Kernel) return true;
    if (descriptor.required_capabilities &&
        (principal.capabilities & descriptor.required_capabilities) !=
            descriptor.required_capabilities) {
        ++denied;
        return false;
    }
    const u32 allowed = (id == descriptor.owner) ? descriptor.owner_rights :
        ((principal.group_id == descriptor.group) ? descriptor.group_rights :
                                                    descriptor.other_rights);
    if ((allowed & requested) != requested) {
        ++denied;
        return false;
    }
    return true;
}

bool validate() {
    kernel::synchronization::LockGuard guard(lock);
    if (!ready || !principals[0].active || principals[0].id != kKernelPrincipal ||
        principals[0].privilege != PrivilegeLevel::Kernel ||
        !(principals[0].capabilities & SystemAdministration)) return false;
    for (u32 i = 0; i < kMaximumPrincipals; ++i) {
        if (!principals[i].active) continue;
        if (!principals[i].id || !valid_capabilities(principals[i].capabilities)) return false;
        for (u32 j = i + 1; j < kMaximumPrincipals; ++j)
            if (principals[j].active && principals[i].id == principals[j].id) return false;
    }
    return true;
}

Statistics statistics() {
    kernel::synchronization::LockGuard guard(lock);
    u32 count = 0;
    for (const auto& principal : principals) if (principal.active) ++count;
    return {count, denied, checks};
}
}
