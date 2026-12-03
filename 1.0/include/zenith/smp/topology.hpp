#pragma once
#include <zenith/types.hpp>
namespace zenith::smp {
inline constexpr u32 kMaximumCpus = 64;
enum class CpuState : u8 { Empty, Discovered, Starting, Online, Failed, Offline };
struct CpuInfo { u32 apic_id; u32 acpi_uid; CpuState state; bool bootstrap; };
bool initialize();
bool add_cpu(u32 apic_id, u32 acpi_uid, bool bootstrap, bool enabled);
bool set_state(u32 apic_id, CpuState state);
bool get_cpu(u32 apic_id, CpuInfo* output);
u32 cpu_count();
u32 online_count();
bool validate();
}
