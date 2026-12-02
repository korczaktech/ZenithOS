#include <zenith/filesystem/vfs.hpp>
#include <zenith/kernel/spinlock.hpp>

namespace zenith::filesystem::vfs {
namespace {
using zenith::u8;
using zenith::u32;
using zenith::u64;
struct MountEntry { char path[kMaximumPathLength]; FilesystemOperations ops; void* context; bool active; };
struct OpenEntry { FileHandle id; u32 mount_index; u32 flags; u64 position; char path[kMaximumPathLength]; bool active; };
MountEntry mounts[kMaximumMounts]{};
OpenEntry files[kMaximumOpenFiles]{};
kernel::synchronization::Spinlock lock;
bool initialized=false;
FileHandle next_handle=1;
Statistics counters{};

u64 length(const char* s) { u64 n=0; if(!s)return 0; while(s[n])++n; return n; }
void copy_string(char* out,const char* in,u64 capacity) {
    u64 i=0; if(!out||capacity==0)return;
    if(in) while(i+1<capacity&&in[i]){out[i]=in[i];++i;}
    out[i]='\0';
}
bool equal(const char* a,const char* b) {
    if(!a||!b)return false; u64 i=0;
    while(a[i]&&b[i]){if(a[i]!=b[i])return false;++i;}
    return a[i]==b[i];
}
bool normalize(const char* input,char* output) {
    if(!input||!output||input[0]!='/')return false;
    const u64 n=length(input); if(n==0||n>=kMaximumPathLength)return false;
    u64 out=0; output[out++]='/';
    if(input[1]=='\0'){output[out]='\0';return true;}
    u64 i=1;
    while(i<n) {
        if(input[i]=='/')return false;
        const u64 begin=i;
        while(i<n&&input[i]!='/') {
            const u8 c=static_cast<u8>(input[i]);
            if(c<0x20||c==0x7F||c=='\\')return false;
            ++i;
        }
        const u64 part=i-begin;
        if(part==0||(part==1&&input[begin]=='.')||
           (part==2&&input[begin]=='.'&&input[begin+1]=='.'))return false;
        if(out>1)output[out++]='/';
        if(out+part>=kMaximumPathLength)return false;
        for(u64 j=0;j<part;++j)output[out++]=input[begin+j];
        if(i<n) {
            ++i;
            if(i==n)break;
        }
    }
    output[out]='\0'; return true;
}
bool prefix_match(const char* path,const char* mount_path) {
    if(equal(mount_path,"/"))return true;
    u64 n=length(mount_path);
    for(u64 i=0;i<n;++i)if(path[i]!=mount_path[i])return false;
    return path[n]=='\0'||path[n]=='/';
}
bool resolve(const char* absolute,u32* index,char* relative) {
    u32 best=kMaximumMounts; u64 best_len=0;
    for(u32 i=0;i<kMaximumMounts;++i) {
        if(!mounts[i].active||!prefix_match(absolute,mounts[i].path))continue;
        const u64 n=length(mounts[i].path);
        if(n>=best_len){best=i;best_len=n;}
    }
    if(best==kMaximumMounts)return false;
    const char* suffix=absolute+best_len;
    if(equal(mounts[best].path,"/"))suffix=absolute;
    if(*suffix=='\0')suffix="/";
    else if(*suffix!='/')return false;
    copy_string(relative,suffix,kMaximumPathLength);
    *index=best; return true;
}
OpenEntry* find_handle(FileHandle id) {
    if(id==0)return nullptr;
    for(auto& f:files)if(f.active&&f.id==id)return &f;
    return nullptr;
}
Status lookup_path(const char* path,u32* mount_index,char* relative,FileInfo* info) {
    char absolute[kMaximumPathLength]{};
    if(!normalize(path,absolute))return Status::InvalidPath;
    if(!resolve(absolute,mount_index,relative))return Status::NotMounted;
    if(!mounts[*mount_index].ops.lookup)return Status::Unsupported;
    return mounts[*mount_index].ops.lookup(mounts[*mount_index].context,relative,info);
}
}

bool initialize() {
    kernel::synchronization::LockGuard guard(lock);
    for(auto& m:mounts)m=MountEntry{};
    for(auto& f:files)f=OpenEntry{};
    next_handle=1; counters=Statistics{}; initialized=true; return true;
}
Status mount(const char* mount_path,const FilesystemOperations& ops,void* context) {
    kernel::synchronization::LockGuard guard(lock);
    if(!initialized||!ops.lookup||!ops.create||!ops.remove||!ops.read||!ops.write||!ops.list)
        return Status::InvalidArgument;
    char normalized[kMaximumPathLength]{};
    if(!normalize(mount_path,normalized))return Status::InvalidPath;
    for(const auto& m:mounts)if(m.active&&equal(m.path,normalized))return Status::AlreadyExists;
    for(auto& m:mounts)if(!m.active){
        copy_string(m.path,normalized,sizeof(m.path));m.ops=ops;m.context=context;m.active=true;
        ++counters.mounts;return Status::Success;
    }
    return Status::NoSpace;
}
Status unmount(const char* mount_path) {
    kernel::synchronization::LockGuard guard(lock);
    char normalized[kMaximumPathLength]{};
    if(!normalize(mount_path,normalized))return Status::InvalidPath;
    for(u32 i=0;i<kMaximumMounts;++i)if(mounts[i].active&&equal(mounts[i].path,normalized)){
        for(const auto& f:files)if(f.active&&f.mount_index==i)return Status::Busy;
        mounts[i]=MountEntry{};if(counters.mounts)--counters.mounts;return Status::Success;
    }
    return Status::NotMounted;
}
Status open(const char* path,u32 flags,FileHandle* out) {
    kernel::synchronization::LockGuard guard(lock);
    if(!initialized||!out||(flags&~static_cast<u32>(Read|Write|Create))||
       !(flags&(Read|Write))||((flags&Create)&&!(flags&Write)))return Status::InvalidArgument;
    *out=0;
    u32 mi=0;char relative[kMaximumPathLength]{};FileInfo info{};
    Status status=lookup_path(path,&mi,relative,&info);
    if(status==Status::NotFound&&(flags&Create)){
        status=mounts[mi].ops.create(mounts[mi].context,relative);
        if(status!=Status::Success)return status;
        status=mounts[mi].ops.lookup(mounts[mi].context,relative,&info);
    }
    if(status!=Status::Success)return status;
    if(info.type!=NodeType::File)return Status::IsDirectory;
    for(auto& f:files)if(!f.active){
        f.id=next_handle++;if(next_handle==0)next_handle=1;
        f.mount_index=mi;f.flags=flags;f.position=0;copy_string(f.path,relative,sizeof(f.path));f.active=true;
        *out=f.id;++counters.opened;++counters.open_files;return Status::Success;
    }
    return Status::TooManyOpenFiles;
}
Status close(FileHandle id) {
    kernel::synchronization::LockGuard guard(lock);
    OpenEntry* f=find_handle(id);if(!f)return Status::InvalidHandle;
    *f=OpenEntry{};if(counters.open_files)--counters.open_files;++counters.closed;return Status::Success;
}
Status read(FileHandle id,void* buffer,u64 size,u64* bytes_read) {
    kernel::synchronization::LockGuard guard(lock);
    if(!bytes_read||(!buffer&&size))return Status::InvalidArgument;*bytes_read=0;
    OpenEntry* f=find_handle(id);if(!f)return Status::InvalidHandle;
    if(!(f->flags&Read))return Status::PermissionDenied;
    auto& m=mounts[f->mount_index];
    Status s=m.ops.read(m.context,f->path,f->position,buffer,size,bytes_read);
    if(s==Status::Success){if(*bytes_read>size)return Status::Corrupt;f->position+=*bytes_read;counters.read_bytes+=*bytes_read;}
    return s;
}
Status write(FileHandle id,const void* buffer,u64 size,u64* bytes_written) {
    kernel::synchronization::LockGuard guard(lock);
    if(!bytes_written||(!buffer&&size))return Status::InvalidArgument;*bytes_written=0;
    OpenEntry* f=find_handle(id);if(!f)return Status::InvalidHandle;
    if(!(f->flags&Write))return Status::PermissionDenied;
    auto& m=mounts[f->mount_index];
    Status s=m.ops.write(m.context,f->path,f->position,buffer,size,bytes_written);
    if(s==Status::Success){if(*bytes_written>size)return Status::Corrupt;f->position+=*bytes_written;counters.written_bytes+=*bytes_written;}
    return s;
}
Status seek(FileHandle id,u64 offset,u8 origin,u64* new_position) {
    kernel::synchronization::LockGuard guard(lock);
    if(!new_position||origin>2)return Status::InvalidArgument;
    OpenEntry* f=find_handle(id);if(!f)return Status::InvalidHandle;
    u64 base=0;
    if(origin==1)base=f->position;
    else if(origin==2){FileInfo info{};auto& m=mounts[f->mount_index];Status s=m.ops.lookup(m.context,f->path,&info);if(s!=Status::Success)return s;base=info.size;}
    if(offset>~static_cast<u64>(0)-base)return Status::InvalidArgument;
    f->position=base+offset;*new_position=f->position;return Status::Success;
}
Status stat(const char* path,FileInfo* info) {
    kernel::synchronization::LockGuard guard(lock);
    if(!info)return Status::InvalidArgument;
    u32 mi=0;char relative[kMaximumPathLength]{};
    return lookup_path(path,&mi,relative,info);
}
Status create(const char* path) {
    kernel::synchronization::LockGuard guard(lock);
    u32 mi=0;char relative[kMaximumPathLength]{};FileInfo info{};
    Status s=lookup_path(path,&mi,relative,&info);if(s==Status::Success)return Status::AlreadyExists;
    if(s!=Status::NotFound)return s;
    return mounts[mi].ops.create(mounts[mi].context,relative);
}
Status remove(const char* path) {
    kernel::synchronization::LockGuard guard(lock);
    u32 mi=0;char relative[kMaximumPathLength]{};FileInfo info{};
    Status s=lookup_path(path,&mi,relative,&info);if(s!=Status::Success)return s;
    for(const auto& f:files)if(f.active&&f.mount_index==mi&&equal(f.path,relative))return Status::Busy;
    return mounts[mi].ops.remove(mounts[mi].context,relative);
}
Status read_directory(const char* path,u32 index,FileInfo* info) {
    kernel::synchronization::LockGuard guard(lock);
    if(!info)return Status::InvalidArgument;
    u32 mi=0;char relative[kMaximumPathLength]{};
    Status s=lookup_path(path,&mi,relative,info);if(s!=Status::Success)return s;
    if(info->type!=NodeType::Directory)return Status::NotDirectory;
    return mounts[mi].ops.list(mounts[mi].context,relative,index,info);
}
Statistics statistics() {
    kernel::synchronization::LockGuard guard(lock);return counters;
}
bool validate() {
    kernel::synchronization::LockGuard guard(lock);
    if(!initialized)return false;
    u32 mount_count=0,open_count=0;
    for(u32 i=0;i<kMaximumMounts;++i)if(mounts[i].active){
        ++mount_count;if(mounts[i].path[0]!='/'||!mounts[i].ops.lookup||!mounts[i].ops.read)return false;
    }
    for(const auto& f:files)if(f.active){
        ++open_count;if(f.id==0||f.mount_index>=kMaximumMounts||!mounts[f.mount_index].active||
            f.path[0]!='/')return false;
        for(const auto& other:files)if(other.active&&other.id==f.id && (&other != &f))return false;
    }
    return mount_count==counters.mounts&&open_count==counters.open_files;
}
}
