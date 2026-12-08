#pragma once
#include <zenith/drivers/device.hpp>
namespace zenith::drivers::audio::ac97 {
enum class SampleFormat : u8 { Unsigned8, Signed16, Signed24, Signed32 };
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
    bool interrupt_enabled;
    u8 active_streams;
};
const Driver* driver();
bool ready();
Information information();
u32 write_samples(const i16* interleaved_stereo, u32 frames);
u32 write_pcm(const void* samples, u32 frames, u8 channels, SampleFormat format);
u32 mix_pcm(const void* samples, u32 frames, u8 channels, SampleFormat format, u8 gain_percent);
u32 open_stream(u8 gain_percent=100);
bool close_stream(u32 stream_id);
bool set_stream_gain(u32 stream_id,u8 gain_percent);
u32 write_stream(u32 stream_id,const void* samples,u32 frames,u8 channels,SampleFormat format);
u8 stream_count();
u32 queued_frames();
bool set_volume(u8 percent);
void poll();
void stop();
}
