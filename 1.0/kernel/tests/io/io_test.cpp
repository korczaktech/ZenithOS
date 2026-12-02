#include <zenith/io/io.hpp>
#include <zenith/security/security.hpp>
#include <cstdio>
using namespace zenith; using namespace zenith::io;
namespace {
struct Buffer { u8 data[64]{}; u64 size=0; bool blocked=false; };
Status rd(void* c,u32,void* out,u64 n,u64* done){auto& b=*static_cast<Buffer*>(c);if(!out||!done)return Status::InvalidArgument;if(b.blocked)return Status::WouldBlock;*done=n<b.size?n:b.size;for(u64 i=0;i<*done;++i)static_cast<u8*>(out)[i]=b.data[i];return Status::Success;}
Status wr(void* c,u32,const void* in,u64 n,u64* done){auto& b=*static_cast<Buffer*>(c);if(!in||!done)return Status::InvalidArgument;if(n>sizeof(b.data))return Status::DeviceError;*done=n; b.size=n;for(u64 i=0;i<n;++i)b.data[i]=static_cast<const u8*>(in)[i];return Status::Success;}
Status ctl(void*,u64 request,void* arg){if(request!=7||!arg)return Status::Unsupported;*static_cast<u32*>(arg)=42;return Status::Success;}
Status pl(void* c,u32 requested,u32* ready){auto& b=*static_cast<Buffer*>(c);*ready=0;if((requested&Readable)&&b.size&&!b.blocked)*ready|=Readable;if(requested&Writable)*ready|=Writable;return Status::Success;}
bool expect(bool v,const char* m){if(!v)std::fprintf(stderr,"FAIL: %s\n",m);return v;}
}
int main(){bool ok=true;\n ok&=expect(zenith::security::initialize(),"initialize security");\n ok&=expect(zenith::security::create_principal(zenith::security::kKernelPrincipal,100,7,zenith::security::PrivilegeLevel::User,0)==zenith::security::Status::Success,"create owner principal");\n ok&=expect(zenith::security::create_principal(zenith::security::kKernelPrincipal,101,7,zenith::security::PrivilegeLevel::User,0)==zenith::security::Status::Success,"create group principal");\n Buffer b{};Device d{"test0",&b,{rd,wr,ctl,pl},CanRead|CanWrite|CanControl|CanPoll,{100,7,zenith::security::Read|zenith::security::Write|zenith::security::Control,zenith::security::Read,0,0}};
ok&=expect(initialize(),"initialize");ok&=expect(register_device(d)==Status::Success,"register device");ok&=expect(register_device(d)==Status::AlreadyExists,"reject duplicate name");
Handle denied=0;ok&=expect(open_as(101,"test0",Write,&denied)==Status::PermissionDenied,"ACL denies group write");\nHandle group=0;ok&=expect(open_as(101,"test0",Read,&group)==Status::Success,"ACL permits group read");ok&=expect(close(group)==Status::Success,"close group handle");\nHandle h=0;ok&=expect(open("test0",Read|Write|ControlAccess,&h)==Status::Success&&h,"kernel opens read/write/control");ok&=expect(read(999,nullptr,0).status==Status::NotOpen,"reject invalid handle even for zero-byte read");ok&=expect(unregister_device("test0")==Status::Busy,"prevent unregister while open");
const char message[]="Zenith I/O";auto w=write(h,message,sizeof(message)-1);ok&=expect(w.status==Status::Success&&w.transferred==sizeof(message)-1,"write bytes");
u32 ready=0;ok&=expect(poll(h,Readable|Writable,&ready)==Status::Success&&(ready&Readable)&&(ready&Writable),"poll readiness");
char output[32]{};auto r=read(h,output,sizeof(output));ok&=expect(r.status==Status::Success&&r.transferred==sizeof(message)-1,"read bytes");for(u64 i=0;i<r.transferred;++i)ok&=expect(output[i]==message[i],"data roundtrip");
u32 control_value=0;ok&=expect(control(h,7,&control_value)==Status::Success&&control_value==42,"control operation");
ok&=expect(close(h)==Status::Success&&close(h)==Status::NotOpen,"close handle");
Handle ro=0;ok&=expect(open("test0",Read,&ro)==Status::Success,"open read only");ok&=expect(write(ro,message,1).status==Status::PermissionDenied,"enforce read-only handle");
b.blocked=true;ok&=expect(read(ro,output,1).status==Status::WouldBlock,"propagate nonblocking state");
ok&=expect(close(ro)==Status::Success,"close read-only handle");ok&=expect(unregister_device("test0")==Status::Success,"unregister device");
ok&=expect(!validate()||statistics().devices==0,"registry statistics");
const auto stats=statistics();ok&=expect(stats.bytes_read==sizeof(message)-1&&stats.bytes_written==sizeof(message)-1,"I/O accounting");
std::puts(ok?"PASS: generic I/O subsystem":"FAIL: generic I/O subsystem");return ok?0:1;}
