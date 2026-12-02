#include <zenith/arch/x86_64/pci.hpp>
#include <cstdio>
using namespace zenith::arch::x86_64::pci;static u32 cfg[256][32][8][64];
static u32 rd(void*,u8 b,u8 s,u8 f,u16 o){return cfg[b][s][f][o>>2];}
static void set(u8 b,u8 s,u8 f,u16 v,u16 d,u8 c,u8 sub,u8 pi,u8 h){cfg[b][s][f][0]=(static_cast<u32>(d)<<16)|v;cfg[b][s][f][2]=(static_cast<u32>(c)<<24)|(static_cast<u32>(sub)<<16)|(static_cast<u32>(pi)<<8);cfg[b][s][f][3]=static_cast<u32>(h)<<16;}
static bool collect(void*x,const DeviceInfo&d){++*static_cast<u32*>(x);return d.vendor_id!=0xFFFF;}
static bool expect(bool v,const char*m){if(!v)std::fprintf(stderr,"FAIL: %s\n",m);return v;}
int main(){for(auto&b:cfg)for(auto&s:b)for(auto&f:s)for(auto&r:f)r=0xFFFFFFFFU;set(0,1,0,0x1234,0x5678,2,0,0,0x80);set(0,1,1,0x1234,0x5679,2,0,0,0);set(2,4,0,0x1AF4,0x1001,1,0x80,0,0);u32 count=0;ConfigAccess a{rd,nullptr};auto r=enumerate(a,collect,&count,16);bool ok=true;ok&=expect(r.discovered==3&&r.delivered==3&&count==3,"multifunction and secondary bus");ok&=expect(r.truncated==0,"no truncation");auto limited=enumerate(a,collect,&count,1);ok&=expect(limited.delivered==1&&limited.truncated==2,"device limit");std::puts(ok?"PASS: PCI enumeration":"FAIL: PCI enumeration");return ok?0:1;}
