#pragma once
#include <zenith/types.hpp>
namespace zenith::power::acpi {
enum class Status : u8 { Success, InvalidArgument, Truncated, BadSignature, BadChecksum, Malformed };
struct RsdpInfo { u8 revision; u64 rsdt_address; u64 xsdt_address; u32 length; };
struct SdtInfo { char signature[5]; u32 length; u8 revision; };
struct Processor { u32 apic_id; u32 acpi_uid; bool enabled; };
struct IoApic { u8 id; u32 address; u32 global_interrupt_base; };
using ProcessorCallback = bool(*)(void*, const Processor&);
using IoApicCallback = bool(*)(void*, const IoApic&);
u8 checksum(const void* data, u64 size);
Status validate_rsdp(const void* data, u64 available, RsdpInfo* output);
Status validate_sdt(const void* data, u64 available, const char* expected_signature, SdtInfo* output);
Status parse_madt(const void* data, u64 available, ProcessorCallback processor_callback, IoApicCallback ioapic_callback, void* context, u32* processor_count, u32* ioapic_count);
}
