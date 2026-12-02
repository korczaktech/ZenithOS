#include <zenith/filesystem/vfs.hpp>
#include <zenith/filesystem/zenithfs.hpp>
#include <stdio.h>

namespace {
using zenith::u8;using zenith::u32;using zenith::u64;
constexpr u64 kSectors=256;
struct Disk { u8 bytes[kSectors*512]{};u64 writes=0;u64 fail_write_at=~static_cast<u64>(0); };
zenith::storage::BlockStatus read_disk(void* context,u64 lba,u32 count,void* out) {
    auto& d=*static_cast<Disk*>(context);if(!out||lba>=kSectors||count>kSectors-lba)return zenith::storage::BlockStatus::OutOfRange;
    auto* dst=static_cast<u8*>(out);for(u64 i=0;i<static_cast<u64>(count)*512;++i)dst[i]=d.bytes[lba*512+i];
    return zenith::storage::BlockStatus::Success;
}
zenith::storage::BlockStatus write_disk(void* context,u64 lba,u32 count,const void* in) {
    auto& d=*static_cast<Disk*>(context);++d.writes;
    if(d.writes==d.fail_write_at)return zenith::storage::BlockStatus::IoError;
    if(!in||lba>=kSectors||count>kSectors-lba)return zenith::storage::BlockStatus::OutOfRange;
    const auto* src=static_cast<const u8*>(in);for(u64 i=0;i<static_cast<u64>(count)*512;++i)d.bytes[lba*512+i]=src[i];
    return zenith::storage::BlockStatus::Success;
}
zenith::storage::BlockStatus flush_disk(void*) { return zenith::storage::BlockStatus::Success; }
bool expect(bool value,const char* name) { if(!value)printf("FAIL: %s\n",name);else printf("PASS: %s\n",name);return value; }
bool mount_all(zenith::storage::BlockDevice& device) {
    using namespace zenith::filesystem;
    if(zenithfs::mount(device)!=vfs::Status::Success)return false;
    if(!vfs::initialize())return false;
    return vfs::mount("/",zenithfs::operations(),nullptr)==vfs::Status::Success;
}
bool read_file(const char* path,char* out,u64 capacity,u64* got) {
    using namespace zenith::filesystem::vfs;
    FileHandle h=0;if(open(path,Read,&h)!=Status::Success)return false;
    const Status s=read(h,out,capacity,got);const Status c=close(h);return s==Status::Success&&c==Status::Success;
}
}

int main() {
    using namespace zenith::filesystem;
    Disk disk{};zenith::storage::BlockDevice device{&disk,kSectors,512,read_disk,write_disk,flush_disk};
    bool ok=true;
    ok&=expect(zenithfs::format(device)==vfs::Status::Success,"formats block device");
    ok&=expect(mount_all(device),"mounts ZenithFS through VFS");
    ok&=expect(zenithfs::validate()&&vfs::validate(),"validates mounted filesystem state");
    ok&=expect(vfs::create("/hello.txt")==vfs::Status::Success,"creates root file");
    ok&=expect(vfs::create("/hello.txt")==vfs::Status::AlreadyExists,"rejects duplicate file");
    vfs::FileHandle handle=0;
    ok&=expect(vfs::open("/hello.txt",vfs::Read|vfs::Write,&handle)==vfs::Status::Success,"opens file for read and write");
    const char first[]="hello ZenithOS";
    u64 written=0;
    ok&=expect(vfs::write(handle,first,sizeof(first)-1,&written)==vfs::Status::Success&&written==sizeof(first)-1,"writes file contents");
    u64 position=0;
    ok&=expect(vfs::seek(handle,0,0,&position)==vfs::Status::Success&&position==0,"seeks to file start");
    char buffer[64]{};u64 got=0;
    ok&=expect(vfs::read(handle,buffer,sizeof(buffer),&got)==vfs::Status::Success&&got==sizeof(first)-1,"reads file contents");
    bool content=true;for(u64 i=0;i<got;++i)if(buffer[i]!=first[i])content=false;
    ok&=expect(content,"read bytes match written bytes");
    ok&=expect(vfs::close(handle)==vfs::Status::Success,"closes file handle");
    vfs::FileInfo info{};
    ok&=expect(vfs::stat("/hello.txt",&info)==vfs::Status::Success&&info.size==sizeof(first)-1,"reports file metadata");
    ok&=expect(vfs::stat("/../hello.txt",&info)==vfs::Status::InvalidPath,"rejects path traversal");
    ok&=expect(vfs::read_directory("/",0,&info)==vfs::Status::Success&&info.type==vfs::NodeType::File,"enumerates root directory");
    ok&=expect(vfs::unmount("/")==vfs::Status::Success,"unmounts VFS root");
    zenithfs::unmount();
    ok&=expect(mount_all(device),"recovers filesystem after remount");
    char recovered[64]{};got=0;
    ok&=expect(read_file("/hello.txt",recovered,sizeof(recovered),&got)&&got==sizeof(first)-1,"reads committed data after remount");
    content=true;for(u64 i=0;i<got;++i)if(recovered[i]!=first[i])content=false;
    ok&=expect(content,"remounted data remains intact");
    vfs::FileHandle busy=0;
    ok&=expect(vfs::open("/hello.txt",vfs::Read,&busy)==vfs::Status::Success,"opens file before busy unmount check");
    written=0;
    ok&=expect(vfs::write(busy,first,sizeof(first)-1,&written)==vfs::Status::PermissionDenied,"read-only handle rejects writes");
    ok&=expect(vfs::unmount("/")==vfs::Status::Busy,"prevents unmount with open handles");
    ok&=expect(vfs::close(busy)==vfs::Status::Success,"closes handle before unmount");
    const u64 before_failure=disk.writes;
    disk.fail_write_at=before_failure+3;
    vfs::FileHandle update=0;
    ok&=expect(vfs::open("/hello.txt",vfs::Write,&update)==vfs::Status::Success,"opens file for crash consistency test");
    const char replacement[]="uncommitted";
    written=0;
    ok&=expect(vfs::write(update,replacement,sizeof(replacement)-1,&written)==vfs::Status::IoError,"reports metadata commit failure");
    disk.fail_write_at=~static_cast<u64>(0);
    ok&=expect(vfs::close(update)==vfs::Status::Success,"closes failed update handle");
    ok&=expect(vfs::unmount("/")==vfs::Status::Success,"unmounts before recovery check");
    zenithfs::unmount();
    ok&=expect(mount_all(device),"mounts previous committed generation after interrupted update");
    recovered[0]='\0';got=0;
    ok&=expect(read_file("/hello.txt",recovered,sizeof(recovered),&got)&&got==sizeof(first)-1,"retains old file after interrupted metadata commit");
    content=true;for(u64 i=0;i<got;++i)if(recovered[i]!=first[i])content=false;
    ok&=expect(content,"old generation data is preserved after interrupted write");
    ok&=expect(vfs::create("/corrupt.bin")==vfs::Status::Success,"creates file for CRC test");
    vfs::FileHandle corrupt_handle=0;
    ok&=expect(vfs::open("/corrupt.bin",vfs::Write|vfs::Read,&corrupt_handle)==vfs::Status::Success,"opens CRC test file");
    written=0;
    ok&=expect(vfs::write(corrupt_handle,first,sizeof(first)-1,&written)==vfs::Status::Success,"writes CRC test file");
    ok&=expect(vfs::close(corrupt_handle)==vfs::Status::Success,"closes CRC test file");
    disk.bytes[15*512] ^= 0x01;
    char corrupt_buffer[64]{};got=0;
    vfs::FileHandle corrupt_reader=0;
    ok&=expect(vfs::open("/corrupt.bin",vfs::Read,&corrupt_reader)==vfs::Status::Success,"opens corrupted file");
    ok&=expect(vfs::read(corrupt_reader,corrupt_buffer,sizeof(corrupt_buffer),&got)==vfs::Status::Corrupt,"CRC detects modified file contents");
    ok&=expect(vfs::close(corrupt_reader)==vfs::Status::Success,"closes corrupted file handle");
    ok&=expect(vfs::remove("/corrupt.bin")==vfs::Status::Success,"removes corrupted test file");
    ok&=expect(vfs::remove("/hello.txt")==vfs::Status::Success,"removes file transactionally");
    ok&=expect(vfs::stat("/hello.txt",&info)==vfs::Status::NotFound,"removed file is no longer visible");
    ok&=expect(zenithfs::validate()&&vfs::validate(),"passes final filesystem invariants");
    const auto stats=zenithfs::statistics();
    ok&=expect(stats.commits>=3&&stats.file_count==0,"reports transaction and file statistics");
    printf(ok?"PASS: VFS and ZenithFS integration\n":"FAIL: VFS and ZenithFS integration\n");
    return ok?0:1;
}
