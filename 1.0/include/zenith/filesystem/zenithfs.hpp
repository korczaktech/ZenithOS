#pragma once
#include <zenith/storage/block.hpp>
#include <zenith/filesystem/vfs.hpp>
namespace zenith::filesystem::zenithfs {
inline constexpr u32 kVersion=1;
inline constexpr u32 kMaximumFiles=32;
inline constexpr u32 kSectorSize=512;
inline constexpr u32 kMetadataSectors=6;
struct Statistics {
    bool mounted;
    u64 generation;
    u32 file_count;
    u64 reads,writes,commits,corruption_errors;
};
vfs::Status format(storage::BlockDevice& device);
vfs::Status mount(storage::BlockDevice& device);
void unmount();
const vfs::FilesystemOperations& operations();
Statistics statistics();
bool validate();
}
