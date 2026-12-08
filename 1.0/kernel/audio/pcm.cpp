#include <zenith/audio/pcm.hpp>
namespace zenith::audio {
bool convert_sample_to_s16(const void* source,SampleEncoding encoding,i16* output) {
    if(!source||!output) return false;
    const auto* bytes=static_cast<const u8*>(source);
    switch(encoding) {
        case SampleEncoding::Unsigned8:
            *output=static_cast<i16>((static_cast<i32>(bytes[0])-128)*256);
            return true;
        case SampleEncoding::Signed16:
            *output=static_cast<i16>(static_cast<u16>(bytes[0])|
                                     (static_cast<u16>(bytes[1])<<8));
            return true;
        case SampleEncoding::Signed24: {
            const u32 value=static_cast<u32>(bytes[0])|
                            (static_cast<u32>(bytes[1])<<8)|
                            (static_cast<u32>(bytes[2])<<16);
            const i32 signed_value=(value&0x800000U)?
                static_cast<i32>(value|0xFF000000U):static_cast<i32>(value);
            *output=static_cast<i16>(signed_value>>8);
            return true;
        }
        case SampleEncoding::Signed32: {
            const u32 value=static_cast<u32>(bytes[0])|
                            (static_cast<u32>(bytes[1])<<8)|
                            (static_cast<u32>(bytes[2])<<16)|
                            (static_cast<u32>(bytes[3])<<24);
            *output=static_cast<i16>(static_cast<i32>(value)>>16);
            return true;
        }
    }
    return false;
}
i16 mix_s16_saturating(i16 current,i16 incoming,u8 gain_percent) {
    if(gain_percent>100) return current;
    const i32 mixed=static_cast<i32>(current)+
        (static_cast<i32>(incoming)*static_cast<i32>(gain_percent))/100;
    if(mixed>32767) return 32767;
    if(mixed< -32768) return -32768;
    return static_cast<i16>(mixed);
}
bool RingBuffer::initialize(void* storage, u64 bytes, PcmFormat format) {
    if (!storage || !bytes || !format.sample_rate ||
        (format.channels != 1 && format.channels != 2) ||
        (format.bits_per_sample != 8 && format.bits_per_sample != 16 && format.bits_per_sample != 24 && format.bits_per_sample != 32))
        return false;
    const u64 frame_size = static_cast<u64>(format.channels) * (format.bits_per_sample / 8);
    if (!frame_size || bytes < frame_size) return false;
    storage_ = static_cast<u8*>(storage); frame_size_ = frame_size; capacity_ = bytes / frame_size;
    format_ = format; reset(); return true;
}
Status RingBuffer::write(const void* input, u64 count, u64* written) {
    if (!written || (!input && count) || !storage_) return Status::InvalidArgument;
    *written = 0; const auto* src = static_cast<const u8*>(input);
    while (*written < count && queued_ < capacity_) {
        for (u64 b = 0; b < frame_size_; ++b) storage_[write_index_ * frame_size_ + b] = src[*written * frame_size_ + b];
        write_index_ = (write_index_ + 1) % capacity_; ++queued_; ++*written; ++frames_written_;
    }
    if (*written != count) { ++overruns_; return Status::Full; }
    return Status::Success;
}
Status RingBuffer::read(void* output, u64 count, u64* read_count) {
    if (!read_count || (!output && count) || !storage_) return Status::InvalidArgument;
    *read_count = 0; auto* dst = static_cast<u8*>(output);
    while (*read_count < count && queued_) {
        for (u64 b = 0; b < frame_size_; ++b) dst[*read_count * frame_size_ + b] = storage_[read_index_ * frame_size_ + b];
        read_index_ = (read_index_ + 1) % capacity_; --queued_; ++*read_count; ++frames_read_;
    }
    if (*read_count != count) { ++underruns_; return Status::Empty; }
    return Status::Success;
}
void RingBuffer::reset() { read_index_ = write_index_ = queued_ = 0; frames_written_ = frames_read_ = overruns_ = underruns_ = 0; }
u64 RingBuffer::capacity_frames() const { return capacity_; }
Statistics RingBuffer::statistics() const { return {frames_written_, frames_read_, overruns_, underruns_, queued_}; }
bool RingBuffer::validate() const {
    if (!storage_ || !capacity_ || !frame_size_ || read_index_ >= capacity_ || write_index_ >= capacity_ || queued_ > capacity_) return false;
    return queued_ == capacity_ || write_index_ == (read_index_ + queued_) % capacity_;
}
}
