#include <zenith/audio/pcm.hpp>
namespace zenith::audio {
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
