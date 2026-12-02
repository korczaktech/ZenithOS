#pragma once
#include <zenith/types.hpp>
#include <zenith/abi/status.hpp>
namespace zenith::drivers {
inline constexpr u32 kMaximumDevices=256,kMaximumDrivers=32,kMaximumResources=6;
inline constexpr u16 kAnyId=0xFFFF;
inline constexpr u8 kAnyClass=0xFF;
enum class BusType:u8{Platform=0,Pci=1};
enum class DeviceState:u8{Empty=0,Discovered=1,Probing=2,Bound=3,Failed=4,Removed=5};
enum class ResourceType:u8{IoPort=0,Mmio=1,Interrupt=2,Dma=3};
struct Resource{ResourceType type;u64 base;u64 length;bool prefetchable;};
struct Device{u64 id;const char* name;BusType bus;u8 bus_number,slot,function;u16 vendor_id,device_id;u8 class_code,subclass,programming_interface,revision,resource_count;Resource resources[kMaximumResources];DeviceState state;const struct Driver* driver;void* driver_data;};
struct DeviceMatch{BusType bus;u16 vendor_id,device_id;u8 class_code,subclass,programming_interface;};
struct Driver{const char* name;DeviceMatch match;bool(*probe)(Device&);void(*remove)(Device&);};
struct Statistics{u32 devices,drivers,bound,failed;};
bool initialize();
abi::Status register_driver(const Driver*);
abi::Status register_device(const Device&);
abi::Status remove_device(u64);
bool bind_device(Device&);
const Device* device_at(u32);
Device* find_device(u64);
u32 device_count();
Statistics statistics();
bool validate();
}
