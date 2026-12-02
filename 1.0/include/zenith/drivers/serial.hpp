#pragma once
#include <zenith/drivers/device.hpp>
namespace zenith::drivers::serial {
bool initialize(u16 base=0x3F8);bool ready();bool transmit_ready();bool receive_ready();void write(char);void write(const char*);bool read(char*);const Driver*driver();
}
