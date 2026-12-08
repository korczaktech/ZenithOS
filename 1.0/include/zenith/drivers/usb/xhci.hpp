#pragma once
#include <zenith/drivers/device.hpp>
#include <zenith/storage/block.hpp>
namespace zenith::drivers::usb::xhci {
enum class Status : u8 { Success, NotInitialized, UnsupportedController, OutOfMemory, Timeout, HardwareError };
struct Information { u16 version; u8 max_slots; u8 max_ports; u8 connected_ports; u8 enabled_slots; u8 addressed_devices; u8 device_descriptors_read; u8 configuration_descriptors_read; u8 mass_storage_interfaces; u8 configured_devices; u8 mass_storage_ready_devices; u32 page_size_mask; bool running; u8 mass_storage_media_ready; u8 mass_storage_sectors_read; u64 mass_storage_capacity_blocks; u32 mass_storage_block_size; };
const Driver* driver();
bool ready();
Information information();
bool block_device(storage::BlockDevice* output);
u32 block_device_count();
bool block_device_at(u32 index, storage::BlockDevice* output);
void poll();
}
