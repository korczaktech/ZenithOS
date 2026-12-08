#pragma once
#include <zenith/types.hpp>
namespace zenith::arch::x86_64::apic {
struct Information { u64 physical_base; u32 apic_id; u32 timer_hz; bool enabled; bool timer_enabled; };
bool initialize();
bool ready();
Information information();
bool send_ipi(u32 destination_apic_id, u8 vector);
bool send_init_assert(u32 destination_apic_id);
bool send_init_deassert(u32 destination_apic_id);
bool send_startup(u32 destination_apic_id,u8 startup_vector);
bool initialize_local_cpu(u32 expected_apic_id);
bool initialize_local_timer();
u32 current_apic_id();
u64 local_timer_ticks(u32 apic_id);
void handle_local_timer();
bool send_self_ipi(u8 vector);
bool register_online_cpu(u32 apic_id);
bool broadcast_tlb_shootdown(u64 virtual_address);
void handle_tlb_shootdown();
void eoi();
void handle_ipi();
u64 ipi_count();
bool self_test();
bool initialize_timer(u32 frequency_hz);
bool timer_active();
}
