#pragma once
#include <zenith/drivers/device.hpp>
#include <zenith/types.hpp>

namespace zenith::drivers::network::e1000 {
enum class Status : u8 { Success, NotInitialized, InvalidArgument, UnsupportedDevice, OutOfMemory, DeviceError, BufferTooSmall, Busy };
struct Statistics { u64 transmitted; u64 received; u64 dropped; u64 transmit_errors; u64 receive_errors; u64 interrupts; bool interrupt_mode; };
const Driver* driver();
Status send(const void* frame, u16 length);
Status receive(void* frame, u16 capacity, u16* received_length);
bool ready();
bool mac_address(u8 output[6]);
Statistics statistics();
}
