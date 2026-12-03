#pragma once
#include <zenith/drivers/device.hpp>
namespace zenith::drivers::audio::ac97 {
struct Information {
    u16 codec_vendor;
    u16 codec_device;
    u32 sample_rate;
    u8 current_descriptor;
    bool controller_ready;
    bool playback_running;
    u32 descriptors_completed;
    u32 fifo_errors;
    u32 underruns;
};
const Driver* driver();
bool ready();
Information information();
void poll();
void stop();
}
