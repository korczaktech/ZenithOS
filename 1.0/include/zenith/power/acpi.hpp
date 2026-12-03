#pragma once
#include <zenith/types.hpp>
namespace zenith::power::acpi {
enum class Status : u8 { Success, InvalidArgument, Truncated, BadSignature, BadChecksum, Malformed, Unsupported };
struct RsdpInfo { u8 revision; u64 rsdt_address; u64 xsdt_address; u32 length; };
struct SdtInfo { char signature[5]; u32 length; u8 revision; };
struct Processor { u32 apic_id; u32 acpi_uid; bool enabled; };
struct IoApic { u8 id; u32 address; u32 global_interrupt_base; };
struct GenericAddress { u8 address_space; u8 bit_width; u8 bit_offset; u8 access_size; u64 address; };
struct FadtInfo { GenericAddress reset_register; u8 reset_value; bool reset_supported; GenericAddress pm1a_control; GenericAddress pm1b_control; u8 pm1_control_length; bool sleep_control_supported; u64 dsdt_address; };
using RegisterWriteCallback = bool(*)(void*, const GenericAddress&, u64);
using RegisterReadCallback = bool(*)(void*, const GenericAddress&, u64*);
using ProcessorCallback = bool(*)(void*, const Processor&);
using IoApicCallback = bool(*)(void*, const IoApic&);
u8 checksum(const void* data, u64 size);
Status validate_rsdp(const void* data, u64 available, RsdpInfo* output);
Status validate_sdt(const void* data, u64 available, const char* expected_signature, SdtInfo* output);
Status parse_madt(const void* data, u64 available, ProcessorCallback processor_callback, IoApicCallback ioapic_callback, void* context, u32* processor_count, u32* ioapic_count);
Status parse_fadt(const void* data, u64 available, FadtInfo* output);
Status parse_s5_sleep_types(const void* dsdt, u64 available, u8* type_a, u8* type_b);
Status request_reset(const FadtInfo& fadt, RegisterWriteCallback write_register, void* context);
Status execute_platform_reset(const FadtInfo& fadt);
Status request_shutdown(const FadtInfo& fadt, u8 sleep_type_a, u8 sleep_type_b,
                        RegisterReadCallback read_register, RegisterWriteCallback write_register,
                        void* context);
Status execute_platform_shutdown(const FadtInfo& fadt, u8 sleep_type_a, u8 sleep_type_b);
}
