#include <zenith/arch/x86_64/pci.hpp>
namespace zenith::arch::x86_64::pci { namespace {
#ifndef ZENITH_PCI_HOST_TEST
constexpr u16 kConfigAddress = 0x0CF8;
constexpr u16 kConfigData = 0x0CFC;
#endif
u16 read16(const ConfigAccess&a,u8 b,u8 s,u8 f,u16 o){u32 v=a.read32(a.context,b,s,f,static_cast<u16>(o&0xFC));return static_cast<u16>((v>>((o&2)*8))&0xFFFF);}
Bar decode(u32 low,u32 high,bool high_valid){Bar b{};if(!low||low==0xFFFFFFFFU)return b;b.valid=true;b.io_space=(low&1U)!=0;if(b.io_space){b.base=low&~3U;return b;}u32 kind=(low>>1)&3U;b.prefetchable=(low&8U)!=0;b.is_64_bit=kind==2U&&high_valid;b.base=static_cast<u64>(low&~0xFU);if(b.is_64_bit)b.base|=static_cast<u64>(high)<<32;return b;}
}
ScanResult enumerate(const ConfigAccess&a,DeviceCallback cb,void*ctx,u32 limit){ScanResult r{};if(!a.read32||!cb||!limit)return r;
for(u32 bus=0;bus<256;++bus)for(u32 slot=0;slot<32;++slot){u32 id0=a.read32(a.context,bus,slot,0,0);if((id0&0xFFFFU)==0xFFFFU)continue;u32 h0=a.read32(a.context,bus,slot,0,0x0C);u32 count=(h0&0x00800000U)?8:1;
for(u32 fn=0;fn<count;++fn){u32 id=fn==0?id0:a.read32(a.context,bus,slot,fn,0);if((id&0xFFFFU)==0xFFFFU)continue;
u32 cr=a.read32(a.context,bus,slot,fn,8),hr=fn?a.read32(a.context,bus,slot,fn,0x0C):h0;DeviceInfo d{};d.bus=bus;d.slot=slot;d.function=fn;d.vendor_id=id&0xFFFFU;d.device_id=id>>16;d.revision=cr;d.programming_interface=cr>>8;d.subclass=cr>>16;d.class_code=cr>>24;d.header_type=(hr>>16)&0x7F;d.command=read16(a,bus,slot,fn,4);d.status=read16(a,bus,slot,fn,6);const u32 interrupt_info=a.read32(a.context,bus,slot,fn,0x3C);d.interrupt_line=static_cast<u8>(interrupt_info&0xFFU);d.interrupt_pin=static_cast<u8>((interrupt_info>>8)&0xFFU);u8 kind=d.header_type&0x7F;d.bar_count=kind==0?6:(kind==1?2:(kind==2?1:0));
for(u8 i=0;i<d.bar_count;++i){u16 off=static_cast<u16>(0x10+i*4);u32 lo=a.read32(a.context,bus,slot,fn,off);bool is64=!(lo&1U)&&(((lo>>1)&3U)==2U);bool has_hi=is64&&i+1<d.bar_count;u32 hi=has_hi?a.read32(a.context,bus,slot,fn,off+4):0;d.bars[i]=decode(lo,hi,has_hi);if(has_hi){++i;d.bars[i]={};}}
++r.discovered;if(r.delivered>=limit){++r.truncated;continue;}if(cb(ctx,d))++r.delivered;
}}
return r;}
#ifndef ZENITH_PCI_HOST_TEST
u32 read_config32(u8 bus,u8 slot,u8 fn,u16 off){if(slot>=32||fn>=8||off>=256||(off&3))return 0xFFFFFFFFU;u32 a=0x80000000U|(static_cast<u32>(bus)<<16)|(static_cast<u32>(slot)<<11)|(static_cast<u32>(fn)<<8)|(off&0xFC);u64 flags;asm volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");asm volatile("outl %0,%1"::"a"(a),"Nd"(kConfigAddress));u32 v;asm volatile("inl %1,%0":"=a"(v):"Nd"(kConfigData));if(flags&(1ULL<<9))asm volatile("sti":::"memory");return v;}
bool write_config32(u8 bus,u8 slot,u8 fn,u16 off,u32 value){
 if(slot>=32||fn>=8||off>=256||(off&3))return false;
 u32 a=0x80000000U|(static_cast<u32>(bus)<<16)|(static_cast<u32>(slot)<<11)|(static_cast<u32>(fn)<<8)|(off&0xFC);
 u64 flags;
 asm volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
 asm volatile("outl %0,%1"::"a"(a),"Nd"(kConfigAddress));
 asm volatile("outl %0,%1"::"a"(value),"Nd"(kConfigData));
 if(flags&(1ULL<<9))asm volatile("sti":::"memory");
 return true;
}
#endif
}
