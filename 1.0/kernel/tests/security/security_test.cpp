#include <zenith/security/security.hpp>
#include <cstdio>
using namespace zenith::security;

namespace {
int failures = 0;
void check(bool value, const char* message) {
    if (!value) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}
}

int main() {
    check(initialize(), "initializes security registry");
    check(!initialize(), "rejects repeated initialization");
    check(validate(), "kernel principal and registry invariants");
    check(has_capability(kKernelPrincipal, SystemAdministration), "kernel has administrative capability");

    check(create_principal(kKernelPrincipal, 100, 7, PrivilegeLevel::User, 0) == Status::Success,
          "creates unprivileged owner");
    check(create_principal(kKernelPrincipal, 101, 7, PrivilegeLevel::User, 0) == Status::Success,
          "creates unprivileged group member");
    check(create_principal(100, 102, 7, PrivilegeLevel::User, 0) == Status::PermissionDenied,
          "user cannot create principals");
    check(create_principal(kKernelPrincipal, 105, 7, PrivilegeLevel::User, ManageSecurity) == Status::Success,
          "kernel can delegate security administration");
    check(create_principal(105, 106, 7, PrivilegeLevel::User, SystemAdministration) == Status::PermissionDenied,
          "delegated administrator cannot create a system administrator");
    check(destroy_principal(kKernelPrincipal, 105) == Status::Success,
          "kernel revokes delegated administrator identity");
    check(create_principal(kKernelPrincipal, 103, 7, PrivilegeLevel::Kernel, 0) == Status::Success,
          "kernel can create a kernel principal");
    check(create_principal(kSystemPrincipal, 107, 7, PrivilegeLevel::Kernel, 0) == Status::PermissionDenied,
          "system service cannot mint a kernel principal");
    check(create_principal(100, 104, 7, PrivilegeLevel::Kernel, 0) == Status::PermissionDenied,
          "user cannot create a Ring 0 principal");
    check(grant_capability(100, 101, SystemAdministration) == Status::PermissionDenied,
          "user cannot grant system administration");
    check(destroy_principal(kKernelPrincipal, 103) == Status::Success,
          "removes temporary kernel principal");
    check(create_principal(kKernelPrincipal, 100, 7, PrivilegeLevel::User, 0) == Status::AlreadyExists,
          "rejects duplicate principal");

    SecurityDescriptor file{100, 7, Read | Write, Read, 0, 0};
    check(validate_descriptor(file), "accepts valid descriptor");
    check(check_access(100, file, Read | Write), "owner receives owner rights");
    check(check_access(101, file, Read), "same group receives group rights");
    check(!check_access(101, file, Write), "group cannot write");
    check(!check_access(101, file, Execute), "denies ungranted execute");
    check(!check_access(999, file, Read), "unknown principal denied");

    check(grant_capability(kKernelPrincipal, 101, ManageDevices) == Status::Success,
          "kernel grants capability");
    check(has_capability(101, ManageDevices), "capability grant visible");
    SecurityDescriptor device{100, 7, 0, Read, 0, ManageDevices};
    check(check_access(101, device, Read), "capability and ACL jointly authorize device access");
    check(revoke_capability(kKernelPrincipal, 101, ManageDevices) == Status::Success,
          "kernel revokes capability");
    check(!check_access(101, device, Read), "revoked capability no longer authorizes");
    check(revoke_capability(100, 101, ManageFilesystem) == Status::PermissionDenied,
          "unprivileged user cannot revoke capability");
    check(!validate_descriptor(SecurityDescriptor{100, 7, Write | Execute, 0, 0, 0}),
          "rejects writable executable ACL");

    check(destroy_principal(kKernelPrincipal, 100) == Status::Success, "kernel removes principal");
    check(!check_access(100, file, Read), "removed principal loses access");
    check(destroy_principal(kKernelPrincipal, kKernelPrincipal) == Status::PermissionDenied,
          "protects kernel principal");
    check(validate(), "registry remains consistent");

    const auto stats = statistics();
    std::fprintf(stderr, "SECURITY_STATS principals=%u denied=%llu checks=%llu\\n", stats.active_principals, static_cast<unsigned long long>(stats.denied_accesses), static_cast<unsigned long long>(stats.policy_checks));
    check(stats.active_principals == 3 && stats.denied_accesses >= 5 && stats.policy_checks >= 8,
          "security statistics");
    if (failures) {
        std::fprintf(stderr, "%d security test(s) failed\n", failures);
        return 1;
    }
    std::puts("PASS: Zenith security policy tests");
    return 0;
}
