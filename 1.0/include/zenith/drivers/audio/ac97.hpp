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
    u32 queued_frames;
    u32 queued_batches_started;
    u8 volume_percent;
};
const Driver* driver();
bool ready();
Information information();
u32 write_samples(const i16* interleaved_stereo, u32 frames);
u32 queued_frames();
bool set_volume(u8 percent);
void poll();
void stop();
}
