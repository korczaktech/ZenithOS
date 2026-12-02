#pragma once
#include <zenith/types.hpp>
namespace zenith::filesystem::vfs {
inline constexpr u32 kMaximumMounts=4;
inline constexpr u32 kMaximumOpenFiles=32;
inline constexpr u32 kMaximumPathLength=96;
inline constexpr u32 kMaximumNameLength=48;
enum class Status:u8 {
    Success=0, InvalidArgument, InvalidPath, NotFound, AlreadyExists, NotMounted,
    IoError, Corrupt, NoSpace, TooManyOpenFiles, InvalidHandle, PermissionDenied,
    NotDirectory, IsDirectory, Unsupported, Busy
};
enum class NodeType:u8 { File=1, Directory=2 };
enum OpenFlags:u32 { Read=1U, Write=2U, Create=4U };
struct FileInfo {
    char name[kMaximumNameLength];
    u64 size;
    u64 id;
    NodeType type;
};
struct FilesystemOperations {
    Status (*lookup)(void*, const char*, FileInfo*);
    Status (*create)(void*, const char*);
    Status (*remove)(void*, const char*);
    Status (*read)(void*, const char*, u64, void*, u64, u64*);
    Status (*write)(void*, const char*, u64, const void*, u64, u64*);
    Status (*list)(void*, const char*, u32, FileInfo*);
};
using FileHandle=u64;
struct Statistics { u32 mounts, open_files; u64 opened, closed, read_bytes, written_bytes; };
bool initialize();
Status mount(const char* mount_path,const FilesystemOperations& operations,void* context);
Status unmount(const char* mount_path);
Status open(const char* path,u32 flags,FileHandle* out);
Status close(FileHandle handle);
Status read(FileHandle handle,void* buffer,u64 size,u64* bytes_read);
Status write(FileHandle handle,const void* buffer,u64 size,u64* bytes_written);
Status seek(FileHandle handle,u64 offset,u8 origin,u64* new_position);
Status stat(const char* path,FileInfo* info);
Status create(const char* path);
Status remove(const char* path);
Status read_directory(const char* path,u32 index,FileInfo* info);
Statistics statistics();
bool validate();
}
