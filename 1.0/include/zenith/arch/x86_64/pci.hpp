#pragma once
#include <zenith/types.hpp>
namespace zenith::arch::x86_64::pci {
struct Bar{u64 base;bool valid,io_space,is_64_bit,prefetchable;};
struct DeviceInfo{u8 bus,slot,function;u16 vendor_id,device_id;u8 revision,programming_interface,subclass,class_code,header_type;u16 command,status;u8 interrupt_line,interrupt_pin,bar_count;Bar bars[6];};
struct ConfigAccess{u32(*read32)(void*,u8,u8,u8,u16);void*context;};
using DeviceCallback=bool(*)(void*,const DeviceInfo&);
struct ScanResult{u32 discovered,delivered,truncated;};
ScanResult enumerate(const ConfigAccess&,DeviceCallback,void*,u32 maximum_devices=256);
u32 read_config32(u8,u8,u8,u16);
bool write_config32(u8,u8,u8,u16,u32);
}
