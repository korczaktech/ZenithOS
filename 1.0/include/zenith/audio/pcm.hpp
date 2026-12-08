#pragma once
#include <zenith/types.hpp>
namespace zenith::audio {
enum class Status : u8 { Success, InvalidArgument, Full, Empty, InvalidFormat };
struct PcmFormat { u32 sample_rate; u8 channels; u8 bits_per_sample; };
enum class SampleEncoding : u8 { Unsigned8, Signed16, Signed24, Signed32 };
bool convert_sample_to_s16(const void* source, SampleEncoding encoding, i16* output);
i16 mix_s16_saturating(i16 current, i16 incoming, u8 gain_percent);
struct Statistics { u64 frames_written; u64 frames_read; u64 overruns; u64 underruns; u64 queued_frames; };
class RingBuffer {
public:
    bool initialize(void* storage, u64 storage_bytes, PcmFormat format);
    Status write(const void* frames, u64 count, u64* written);
    Status read(void* frames, u64 count, u64* read);
    void reset();
    u64 capacity_frames() const;
    Statistics statistics() const;
    bool validate() const;
private:
    u8* storage_ = nullptr;
    u64 capacity_ = 0, read_index_ = 0, write_index_ = 0, queued_ = 0;
    u64 frame_size_ = 0, frames_written_ = 0, frames_read_ = 0, overruns_ = 0, underruns_ = 0;
    PcmFormat format_{};
};
}
