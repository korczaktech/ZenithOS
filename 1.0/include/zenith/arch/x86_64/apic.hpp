#pragma once
#include <zenith/types.hpp>
namespace zenith::arch::x86_64::apic {
struct Information { u64 physical_base; u32 apic_id; bool enabled; };
bool initialize();
bool ready();
Information information();
bool send_ipi(u32 destination_apic_id, u8 vector);
bool send_self_ipi(u8 vector);
void eoi();
void handle_ipi();
u64 ipi_count();
bool self_test();
}
