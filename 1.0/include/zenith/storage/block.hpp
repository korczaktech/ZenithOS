#pragma once
#include <zenith/types.hpp>
namespace zenith::storage {
enum class BlockStatus : u8 { Success=0, InvalidArgument=1, OutOfRange=2, IoError=3, Unsupported=4 };
struct BlockDevice {
    void* context;
    u64 sector_count;
    u32 sector_size;
    BlockStatus (*read)(void*, u64, u32, void*);
    BlockStatus (*write)(void*, u64, u32, const void*);
    BlockStatus (*flush)(void*);
};
inline bool valid(const BlockDevice& d) {
    return d.context && d.sector_count != 0 && d.sector_size == 512 &&
           d.read && d.write && d.flush;
}
inline BlockStatus read_blocks(BlockDevice& d, u64 lba, u32 count, void* out) {
    if (!valid(d) || !out || count == 0) return BlockStatus::InvalidArgument;
    if (lba >= d.sector_count || static_cast<u64>(count) > d.sector_count - lba)
        return BlockStatus::OutOfRange;
    return d.read(d.context, lba, count, out);
}
inline BlockStatus write_blocks(BlockDevice& d, u64 lba, u32 count, const void* in) {
    if (!valid(d) || !in || count == 0) return BlockStatus::InvalidArgument;
    if (lba >= d.sector_count || static_cast<u64>(count) > d.sector_count - lba)
        return BlockStatus::OutOfRange;
    return d.write(d.context, lba, count, in);
}
inline BlockStatus flush(BlockDevice& d) {
    if (!valid(d)) return BlockStatus::InvalidArgument;
    return d.flush(d.context);
}
}
