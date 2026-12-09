#pragma once
#include <zenith/types.hpp>
namespace zenith::power::acpi {
enum class Status : u8 { Success, InvalidArgument, Truncated, BadSignature, BadChecksum, Malformed, Unsupported };
struct RsdpInfo { u8 revision; u64 rsdt_address; u64 xsdt_address; u32 length; };
struct SdtInfo { char signature[5]; u32 length; u8 revision; };
struct Processor { u32 apic_id; u32 acpi_uid; bool enabled; };
struct IoApic { u8 id; u32 address; u32 global_interrupt_base; };
enum class AmlScalarType:u8 { Integer,String };
struct AmlScalar { AmlScalarType type;u64 integer;char string[32]; };
struct AmlPackage { u8 count;AmlScalar elements[16]; };
using AmlRegionReadCallback=bool(*)(void*,u8 address_space,u64 address,u8 bit_offset,u8 bit_width,u64* value);
struct AmlIo { AmlRegionReadCallback read;void* context; };
struct BatteryInfo {
    u32 power_unit,design_capacity,last_full_charge_capacity,technology,design_voltage;
    u32 warning_capacity,low_capacity,granularity1,granularity2;
    char model_number[32],serial_number[32],battery_type[32],oem_info[32];
};
struct BatteryStatus { u32 state,present_rate,remaining_capacity,present_voltage; };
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
Status evaluate_aml_method(const void* table,u64 available,const char name[4],AmlPackage* output);
Status evaluate_aml_method_with_io(const void* table,u64 available,const char name[4],const AmlIo* io,AmlPackage* output);
Status initialize_platform_aml_io(AmlIo* output);
Status read_thermal_zone_temperature(const void* table,u64 available,u64* tenths_kelvin);
Status read_thermal_zone_temperature_with_io(const void* table,u64 available,const AmlIo* io,u64* tenths_kelvin);
Status read_battery_info(const void* table,u64 available,BatteryInfo* output);
Status read_battery_info_with_io(const void* table,u64 available,const AmlIo* io,BatteryInfo* output);
Status read_battery_status(const void* table,u64 available,BatteryStatus* output);
Status read_battery_status_with_io(const void* table,u64 available,const AmlIo* io,BatteryStatus* output);
Status request_reset(const FadtInfo& fadt, RegisterWriteCallback write_register, void* context);
Status execute_platform_reset(const FadtInfo& fadt);
Status request_shutdown(const FadtInfo& fadt, u8 sleep_type_a, u8 sleep_type_b,
                        RegisterReadCallback read_register, RegisterWriteCallback write_register,
                        void* context);
Status execute_platform_shutdown(const FadtInfo& fadt, u8 sleep_type_a, u8 sleep_type_b);
}
