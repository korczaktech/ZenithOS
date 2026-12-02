#include <zenith/filesystem/zenithfs.hpp>
#include <zenith/kernel/spinlock.hpp>

namespace zenith::filesystem::zenithfs {
namespace {
using zenith::u8;
using zenith::u32;
using zenith::u64;
using zenith::i32;
constexpr u64 kSuperMagic=0x5A454E4954484653ULL;
constexpr u64 kMetadataMagic=0x5A454E4954484D44ULL;
constexpr u64 kMetadataA=2;
constexpr u64 kMetadataB=kMetadataA+kMetadataSectors;
constexpr u64 kDataStart=kMetadataB+kMetadataSectors;
constexpr u32 kVersionValue=1;
constexpr u32 kNoFlags=0;
struct __attribute__((packed)) Superblock {
    u64 magic;
    u32 version;
    u32 sector_size;
    u64 total_sectors;
    u64 metadata_lba[2];
    u32 metadata_sectors;
    u32 reserved0;
    u64 data_start_lba;
    u64 generation;
    u32 metadata_slot;
    u32 crc32;
};
struct __attribute__((packed)) MetadataHeader {
    u64 magic;
    u32 version;
    u32 header_size;
    u64 generation;
    u32 entry_count;
    u32 entry_size;
    u32 crc32;
    u32 reserved;
};
struct __attribute__((packed)) Entry {
    char name[vfs::kMaximumNameLength];
    u64 size;
    u64 start_lba;
    u64 sector_count;
    u32 crc32;
    u32 flags;
};
struct __attribute__((packed)) MetadataImage {
    MetadataHeader header;
    Entry entries[kMaximumFiles];
};
static_assert(sizeof(Entry)==80);
static_assert(sizeof(MetadataImage)<=kMetadataSectors*kSectorSize);

struct Volume {
    storage::BlockDevice device{};
    MetadataImage metadata{};
    MetadataImage candidate{};
    MetadataImage loaded{};
    u8 metadata_io[kMetadataSectors*kSectorSize]{};
    u8 sector[kSectorSize]{};
    u8 scratch[kSectorSize]{};
    bool mounted=false;
    u32 active_slot=0;
    u32 active_superblock=0;
    u64 reads=0,writes=0,commits=0,corruption_errors=0;
} volume;
kernel::synchronization::Spinlock lock;

u64 string_length(const char* s) { u64 n=0;if(!s)return 0;while(s[n])++n;return n; }
void zero(void* ptr,u64 size) { auto* p=static_cast<u8*>(ptr);for(u64 i=0;i<size;++i)p[i]=0; }
void copy(void* dst,const void* src,u64 size) { auto* d=static_cast<u8*>(dst);const auto* s=static_cast<const u8*>(src);for(u64 i=0;i<size;++i)d[i]=s[i]; }
bool equal(const char* a,const char* b) { if(!a||!b)return false;u64 i=0;while(a[i]&&b[i]){if(a[i]!=b[i])return false;++i;}return a[i]==b[i]; }
u32 crc_update(u32 crc,const u8* data,u64 size) {
    for(u64 i=0;i<size;++i){crc^=data[i];for(u32 bit=0;bit<8;++bit)crc=(crc>>1)^(0xEDB88320U&static_cast<u32>(-static_cast<i32>(crc&1U)));}
    return crc;
}
u32 crc32(const void* data,u64 size) { return ~crc_update(0xFFFFFFFFU,static_cast<const u8*>(data),size); }
bool valid_name(const char* name) {
    if(!name)return false;u64 n=string_length(name);if(n==0||n>=vfs::kMaximumNameLength)return false;
    for(u64 i=0;i<n;++i){const u8 c=static_cast<u8>(name[i]);if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-'))return false;}
    return true;
}
bool valid_entry_name(const char* name) {
    if(!name)return false;u64 n=0;while(n<vfs::kMaximumNameLength&&name[n])++n;
    if(n==0||n>=vfs::kMaximumNameLength)return false;
    for(u64 i=0;i<n;++i){const u8 c=static_cast<u8>(name[i]);if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-'))return false;}
    return true;
}
bool parse_path(const char* path,char* name) {
    if(!path||!name||path[0]!='/'||path[1]=='\0')return false;
    u64 n=string_length(path);if(n<2||n>vfs::kMaximumNameLength)return false;
    for(u64 i=1;i<n;++i)if(path[i]=='/')return false;
    copy(name,path+1,n);name[n-1]='\0';return valid_name(name);
}
vfs::Status block_status(storage::BlockStatus s) {
    if(s==storage::BlockStatus::Success)return vfs::Status::Success;
    if(s==storage::BlockStatus::OutOfRange)return vfs::Status::Corrupt;
    if(s==storage::BlockStatus::InvalidArgument)return vfs::Status::InvalidArgument;
    return vfs::Status::IoError;
}
bool read_sector(u64 lba,u8* out) {
    return storage::read_blocks(volume.device,lba,1,out)==storage::BlockStatus::Success;
}
bool write_sector(u64 lba,const u8* in) {
    return storage::write_blocks(volume.device,lba,1,in)==storage::BlockStatus::Success;
}
bool flush_device() { return storage::flush(volume.device)==storage::BlockStatus::Success; }
u32 super_crc(Superblock sb) { sb.crc32=0;return crc32(&sb,sizeof(sb)); }
u32 metadata_crc(MetadataImage image) { image.header.crc32=0;return crc32(&image,sizeof(image)); }
void build_superblock(Superblock& sb,u64 generation,u32 slot) {
    zero(&sb,sizeof(sb));sb.magic=kSuperMagic;sb.version=kVersionValue;sb.sector_size=kSectorSize;
    sb.total_sectors=volume.device.sector_count;sb.metadata_lba[0]=kMetadataA;sb.metadata_lba[1]=kMetadataB;
    sb.metadata_sectors=kMetadataSectors;sb.data_start_lba=kDataStart;sb.generation=generation;
    sb.metadata_slot=slot;sb.crc32=super_crc(sb);
}
bool valid_superblock(const Superblock& sb) {
    return sb.magic==kSuperMagic&&sb.version==kVersionValue&&sb.sector_size==kSectorSize&&
        sb.total_sectors==volume.device.sector_count&&sb.metadata_lba[0]==kMetadataA&&
        sb.metadata_lba[1]==kMetadataB&&sb.metadata_sectors==kMetadataSectors&&
        sb.data_start_lba==kDataStart&&sb.metadata_slot<2&&sb.generation!=0&&
        sb.crc32==super_crc(sb)&&volume.device.sector_count>kDataStart;
}
bool metadata_valid(const MetadataImage& image,u64 generation) {
    const auto& h=image.header;
    if(h.magic!=kMetadataMagic||h.version!=kVersionValue||h.header_size!=sizeof(MetadataHeader)||
       h.generation!=generation||h.entry_count>kMaximumFiles||h.entry_size!=sizeof(Entry)||
       h.crc32!=metadata_crc(image))return false;
    for(u32 i=0;i<h.entry_count;++i) {
        const Entry& e=image.entries[i];
        if(!valid_entry_name(e.name)||e.flags!=kNoFlags||e.size>e.sector_count*kSectorSize)return false;
        if((e.sector_count==0&&(e.size!=0||e.start_lba!=0))||
           (e.sector_count!=0&&(e.start_lba<kDataStart||e.start_lba>=volume.device.sector_count||
             e.sector_count>volume.device.sector_count-e.start_lba)))return false;
        for(u32 j=0;j<i;++j) {
            const Entry& p=image.entries[j];
            if(equal(e.name,p.name))return false;
            if(e.sector_count&&p.sector_count&&e.start_lba<p.start_lba+p.sector_count&&
               p.start_lba<e.start_lba+e.sector_count)return false;
        }
    }
    return true;
}
bool read_metadata(u32 slot,u64 generation,MetadataImage* out) {
    if(!out||slot>1)return false;
    const u64 lba=slot==0?kMetadataA:kMetadataB;
    if(storage::read_blocks(volume.device,lba,kMetadataSectors,volume.metadata_io)!=storage::BlockStatus::Success)return false;
    zero(out,sizeof(*out));copy(out,volume.metadata_io,sizeof(*out));
    return metadata_valid(*out,generation);
}
bool write_metadata(u32 slot,MetadataImage& image) {
    image.header.magic=kMetadataMagic;image.header.version=kVersionValue;
    image.header.header_size=sizeof(MetadataHeader);image.header.entry_size=sizeof(Entry);
    image.header.crc32=0;image.header.crc32=metadata_crc(image);
    zero(volume.metadata_io,sizeof(volume.metadata_io));copy(volume.metadata_io,&image,sizeof(image));
    const u64 lba=slot==0?kMetadataA:kMetadataB;
    return storage::write_blocks(volume.device,lba,kMetadataSectors,volume.metadata_io)==storage::BlockStatus::Success&&flush_device();
}
bool write_superblock(u32 index,u64 generation,u32 slot) {
    Superblock sb{};build_superblock(sb,generation,slot);zero(volume.sector,sizeof(volume.sector));
    copy(volume.sector,&sb,sizeof(sb));
    return write_sector(index,volume.sector)&&flush_device();
}
bool commit(MetadataImage& candidate) {
    if(!volume.mounted)return false;
    const u64 generation=volume.metadata.header.generation+1;
    if(generation==0)return false;
    const u32 slot=volume.active_slot^1U;
    const u32 sb_index=volume.active_superblock^1U;
    candidate.header.generation=generation;candidate.header.entry_count=candidate.header.entry_count;
    if(!write_metadata(slot,candidate))return false;
    if(!write_superblock(sb_index,generation,slot))return false;
    volume.metadata=candidate;volume.active_slot=slot;volume.active_superblock=sb_index;++volume.commits;
    return true;
}
i32 find_entry(const MetadataImage& image,const char* name) {
    for(u32 i=0;i<image.header.entry_count;++i)if(equal(image.entries[i].name,name))return static_cast<i32>(i);
    return -1;
}
bool find_extent(u64 sectors,u64* start) {
    if(!start||sectors==0)return false;
    u64 candidate=kDataStart;
    while(candidate<=volume.device.sector_count&&sectors<=volume.device.sector_count-candidate) {
        bool moved=false;
        for(u32 i=0;i<volume.metadata.header.entry_count;++i) {
            const Entry& e=volume.metadata.entries[i];if(e.sector_count==0)continue;
            if(candidate<e.start_lba+e.sector_count&&e.start_lba<candidate+sectors) {
                candidate=e.start_lba+e.sector_count;moved=true;break;
            }
        }
        if(!moved){*start=candidate;return true;}
    }
    return false;
}
bool compute_extent_crc(u64 start,u64 size,u32* result) {
    if(!result)return false;u32 crc=0xFFFFFFFFU;u64 remaining=size;
    for(u64 i=0;remaining;++i) {
        if(!read_sector(start+i,volume.scratch))return false;
        const u64 take=remaining>kSectorSize?kSectorSize:remaining;
        crc=crc_update(crc,volume.scratch,take);remaining-=take;
    }
    *result=~crc;return true;
}
vfs::Status lookup(void*,const char* path,vfs::FileInfo* info) {
    if(!volume.mounted||!path||!info)return vfs::Status::InvalidArgument;
    if(equal(path,"/")){zero(info,sizeof(*info));info->name[0]='/';info->type=vfs::NodeType::Directory;info->id=1;info->size=volume.metadata.header.entry_count;return vfs::Status::Success;}
    char name[vfs::kMaximumNameLength]{};if(!parse_path(path,name))return vfs::Status::InvalidPath;
    const i32 index=find_entry(volume.metadata,name);if(index<0)return vfs::Status::NotFound;
    const Entry& e=volume.metadata.entries[static_cast<u32>(index)];zero(info,sizeof(*info));
    copy(info->name,e.name,string_length(e.name)+1);info->size=e.size;info->id=static_cast<u64>(index)+2;info->type=vfs::NodeType::File;
    return vfs::Status::Success;
}
vfs::Status create_file(void*,const char* path) {
    if(!volume.mounted)return vfs::Status::NotMounted;
    char name[vfs::kMaximumNameLength]{};if(!parse_path(path,name))return vfs::Status::InvalidPath;
    if(find_entry(volume.metadata,name)>=0)return vfs::Status::AlreadyExists;
    if(volume.metadata.header.entry_count>=kMaximumFiles)return vfs::Status::NoSpace;
    volume.candidate=volume.metadata;Entry& e=volume.candidate.entries[volume.candidate.header.entry_count++];
    zero(&e,sizeof(e));copy(e.name,name,string_length(name)+1);e.flags=kNoFlags;
    return commit(volume.candidate)?vfs::Status::Success:vfs::Status::IoError;
}
vfs::Status remove_file(void*,const char* path) {
    if(!volume.mounted)return vfs::Status::NotMounted;
    char name[vfs::kMaximumNameLength]{};if(!parse_path(path,name))return vfs::Status::InvalidPath;
    const i32 found=find_entry(volume.metadata,name);if(found<0)return vfs::Status::NotFound;
    volume.candidate=volume.metadata;const u32 index=static_cast<u32>(found);
    for(u32 i=index;i+1<volume.candidate.header.entry_count;++i)volume.candidate.entries[i]=volume.candidate.entries[i+1];
    zero(&volume.candidate.entries[volume.candidate.header.entry_count-1],sizeof(Entry));
    --volume.candidate.header.entry_count;
    return commit(volume.candidate)?vfs::Status::Success:vfs::Status::IoError;
}
vfs::Status read_file(void*,const char* path,u64 offset,void* buffer,u64 size,u64* bytes_read) {
    if(!volume.mounted||!bytes_read||(!buffer&&size))return vfs::Status::InvalidArgument;*bytes_read=0;
    char name[vfs::kMaximumNameLength]{};if(!parse_path(path,name))return vfs::Status::InvalidPath;
    const i32 found=find_entry(volume.metadata,name);if(found<0)return vfs::Status::NotFound;
    const Entry& e=volume.metadata.entries[static_cast<u32>(found)];
    if(offset>=e.size||size==0)return vfs::Status::Success;
    u32 actual_crc=0;if(!compute_extent_crc(e.start_lba,e.size,&actual_crc)||actual_crc!=e.crc32){++volume.corruption_errors;return vfs::Status::Corrupt;}
    u64 remaining=e.size-offset;if(remaining>size)remaining=size;u64 done=0;
    while(done<remaining) {
        const u64 absolute=offset+done;const u64 sector_index=absolute/kSectorSize;const u64 within=absolute%kSectorSize;
        if(!read_sector(e.start_lba+sector_index,volume.scratch))return vfs::Status::IoError;
        u64 take=kSectorSize-within;if(take>remaining-done)take=remaining-done;
        copy(static_cast<u8*>(buffer)+done,volume.scratch+within,take);done+=take;
    }
    *bytes_read=done;++volume.reads;return vfs::Status::Success;
}
vfs::Status write_file(void*,const char* path,u64 offset,const void* buffer,u64 size,u64* bytes_written) {
    if(!volume.mounted||!bytes_written||(!buffer&&size))return vfs::Status::InvalidArgument;*bytes_written=0;
    if(size==0)return vfs::Status::Success;
    if(offset>~static_cast<u64>(0)-size)return vfs::Status::InvalidArgument;
    char name[vfs::kMaximumNameLength]{};if(!parse_path(path,name))return vfs::Status::InvalidPath;
    const i32 found=find_entry(volume.metadata,name);if(found<0)return vfs::Status::NotFound;
    const Entry old=volume.metadata.entries[static_cast<u32>(found)];
    const u64 end=offset+size;const u64 new_size=end>old.size?end:old.size;
    if(new_size>~static_cast<u64>(0)-(kSectorSize-1))return vfs::Status::InvalidArgument;
    const u64 sectors=(new_size+kSectorSize-1)/kSectorSize;u64 new_start=0;
    if(!find_extent(sectors,&new_start))return vfs::Status::NoSpace;
    const auto* input=static_cast<const u8*>(buffer);
    for(u64 i=0;i<sectors;++i) {
        zero(volume.scratch,kSectorSize);
        if(i<old.sector_count&&!read_sector(old.start_lba+i,volume.scratch))return vfs::Status::IoError;
        const u64 sector_begin=i*kSectorSize,sector_end=sector_begin+kSectorSize;
        const u64 patch_begin=offset>sector_begin?offset:sector_begin;
        const u64 patch_end=end<sector_end?end:sector_end;
        if(patch_end>patch_begin)copy(volume.scratch+(patch_begin-sector_begin),input+(patch_begin-offset),patch_end-patch_begin);
        if(!write_sector(new_start+i,volume.scratch))return vfs::Status::IoError;
    }
    if(!flush_device())return vfs::Status::IoError;
    u32 data_crc=0;if(!compute_extent_crc(new_start,new_size,&data_crc))return vfs::Status::IoError;
    volume.candidate=volume.metadata;Entry& updated=volume.candidate.entries[static_cast<u32>(found)];
    updated.size=new_size;updated.start_lba=new_start;updated.sector_count=sectors;updated.crc32=data_crc;
    if(!commit(volume.candidate))return vfs::Status::IoError;
    *bytes_written=size;++volume.writes;return vfs::Status::Success;
}
vfs::Status list_directory(void*,const char* path,u32 index,vfs::FileInfo* info) {
    if(!volume.mounted||!path||!info)return vfs::Status::InvalidArgument;
    if(!equal(path,"/"))return vfs::Status::NotDirectory;
    if(index>=volume.metadata.header.entry_count)return vfs::Status::NotFound;
    const Entry& e=volume.metadata.entries[index];zero(info,sizeof(*info));copy(info->name,e.name,string_length(e.name)+1);
    info->size=e.size;info->id=static_cast<u64>(index)+2;info->type=vfs::NodeType::File;return vfs::Status::Success;
}
const vfs::FilesystemOperations ops{lookup,create_file,remove_file,read_file,write_file,list_directory};
}

vfs::Status format(storage::BlockDevice& device) {
    kernel::synchronization::LockGuard guard(lock);
    if(!storage::valid(device)||device.sector_count<=kDataStart+1)return vfs::Status::InvalidArgument;
    volume.device=device;volume.mounted=false;zero(&volume.metadata,sizeof(volume.metadata));
    volume.metadata.header.generation=1;volume.metadata.header.entry_count=0;
    if(!write_metadata(0,volume.metadata))return vfs::Status::IoError;
    if(!write_superblock(0,1,0))return vfs::Status::IoError;
    if(!write_superblock(1,1,0))return vfs::Status::IoError;
    return vfs::Status::Success;
}
vfs::Status mount(storage::BlockDevice& device) {
    kernel::synchronization::LockGuard guard(lock);
    if(!storage::valid(device)||device.sector_count<=kDataStart+1)return vfs::Status::InvalidArgument;
    volume.device=device;volume.mounted=false;bool found=false;u64 best_generation=0;u32 best_sb=0,best_slot=0;
    for(u32 index=0;index<2;++index) {
        if(!read_sector(index,volume.sector))continue;
        Superblock sb{};copy(&sb,volume.sector,sizeof(sb));if(!valid_superblock(sb))continue;
        if(!read_metadata(sb.metadata_slot,sb.generation,&volume.loaded))continue;
        if(!found||sb.generation>best_generation){volume.metadata=volume.loaded;best_generation=sb.generation;best_sb=index;best_slot=sb.metadata_slot;found=true;}
    }
    if(!found)return vfs::Status::Corrupt;
    volume.active_superblock=best_sb;volume.active_slot=best_slot;volume.mounted=true;return vfs::Status::Success;
}
void unmount() {
    kernel::synchronization::LockGuard guard(lock);volume.mounted=false;zero(&volume.metadata,sizeof(volume.metadata));
}
const vfs::FilesystemOperations& operations(){return ops;}
Statistics statistics() {
    kernel::synchronization::LockGuard guard(lock);
    return {volume.mounted,volume.metadata.header.generation,volume.metadata.header.entry_count,volume.reads,volume.writes,volume.commits,volume.corruption_errors};
}
bool validate() {
    kernel::synchronization::LockGuard guard(lock);
    if(!volume.mounted||!storage::valid(volume.device)||!metadata_valid(volume.metadata,volume.metadata.header.generation))return false;
    return volume.active_slot<2&&volume.active_superblock<2;
}
}
