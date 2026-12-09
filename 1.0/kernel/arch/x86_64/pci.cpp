#include <zenith/arch/x86_64/pci.hpp>
#include <zenith/mm/virtual.hpp>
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
namespace {
bool find_capability(u8 bus,u8 slot,u8 fn,u8 wanted,u8* found) {
 if(!found) return false;
 const u32 status=read_config32(bus,slot,fn,4);
 if(status==0xFFFFFFFFU||!((status>>20)&1U)) return false;
 u8 pointer=static_cast<u8>(read_config32(bus,slot,fn,0x34)&0xFFU);
 bool visited[64]{};
 for(u32 count=0;count<48&&pointer>=0x40&&pointer<=0xFC;++count) {
  if(pointer&3U) return false;
  const u32 index=pointer>>2;
  if(visited[index]) return false;
  visited[index]=true;
  const u32 header=read_config32(bus,slot,fn,pointer);
  if(header==0xFFFFFFFFU) return false;
  if(static_cast<u8>(header)==wanted) {*found=pointer;return true;}
  pointer=static_cast<u8>((header>>8)&0xFFU);
  if(!pointer) break;
 }
 return false;
}
bool set_intx_disabled(u8 bus,u8 slot,u8 fn,bool disabled) {
 const u32 command=read_config32(bus,slot,fn,4);
 if(command==0xFFFFFFFFU) return false;
 u16 value=static_cast<u16>(command&0xFFFFU);
 if(disabled) value=static_cast<u16>(value|(1U<<10));
 else value=static_cast<u16>(value&~(1U<<10));
 return write_config32(bus,slot,fn,4,value);
}
bool write_msi_message(u8 bus,u8 slot,u8 fn,u8 cap,u16 control,u8 vector,u32 destination) {
 const bool is64=(control&(1U<<7))!=0;
 const bool maskable=(control&(1U<<8))!=0;
 const u32 address=0xFEE00000U|(destination<<12);
 if(!write_config32(bus,slot,fn,static_cast<u16>(cap+4),address)) return false;
 u16 data_offset=static_cast<u16>(cap+8);
 if(is64) {
  if(!write_config32(bus,slot,fn,static_cast<u16>(cap+8),0)) return false;
  data_offset=static_cast<u16>(cap+12);
 }
 const u32 data=read_config32(bus,slot,fn,data_offset);
 if(data==0xFFFFFFFFU||!write_config32(bus,slot,fn,data_offset,
       (data&0xFFFF0000U)|vector)) return false;
 if(maskable) {
  const u16 mask_offset=static_cast<u16>(data_offset+4);
  const u32 mask=read_config32(bus,slot,fn,mask_offset);
  if(mask==0xFFFFFFFFU||!write_config32(bus,slot,fn,mask_offset,mask&~1U)) return false;
 }
 control=static_cast<u16>((control&~0x0070U)|1U);
 const u16 control_dword=static_cast<u16>(cap&0xFCU);
 u32 old=read_config32(bus,slot,fn,control_dword);
 const u32 updated=(old&0x0000FFFFU)|(static_cast<u32>(control)<<16);
 return old!=0xFFFFFFFFU&&write_config32(bus,slot,fn,control_dword,updated);
}
}
bool enable_msi(u8 bus,u8 slot,u8 fn,u8 vector,u32 destination) {
 if(slot>=32||fn>=8||vector<32||destination>255) return false;
 u8 cap=0;
 if(!find_capability(bus,slot,fn,0x05,&cap)) return false;
 const u32 header=read_config32(bus,slot,fn,cap);
 if(header==0xFFFFFFFFU) return false;
 const u16 control=static_cast<u16>(header>>16);
 if(!write_msi_message(bus,slot,fn,cap,control,vector,destination)) return false;
 if(!set_intx_disabled(bus,slot,fn,true)) { (void)disable_msi(bus,slot,fn);return false; }
 return true;
}
bool disable_msi(u8 bus,u8 slot,u8 fn) {
 u8 cap=0;if(!find_capability(bus,slot,fn,0x05,&cap)) return false;
 const u32 header=read_config32(bus,slot,fn,cap);if(header==0xFFFFFFFFU)return false;
 const u16 control=static_cast<u16>(header>>16)&~1U;
 const u32 old=read_config32(bus,slot,fn,cap&0xFCU);
 if(old==0xFFFFFFFFU||!write_config32(bus,slot,fn,cap&0xFCU,
      (old&0x0000FFFFU)|(static_cast<u32>(control)<<16))) return false;
 return set_intx_disabled(bus,slot,fn,false);
}
bool enable_msix(u8 bus,u8 slot,u8 fn,const Bar* bars,u8 bar_count,u8 vector,u32 destination) {
 if(slot>=32||fn>=8||!bars||!bar_count||bar_count>6||vector<32||destination>255) return false;
 u8 cap=0;if(!find_capability(bus,slot,fn,0x11,&cap)) return false;
 const u32 header=read_config32(bus,slot,fn,cap);
 const u32 table=read_config32(bus,slot,fn,static_cast<u16>(cap+4));
 if(header==0xFFFFFFFFU||table==0xFFFFFFFFU) return false;
 u16 control=static_cast<u16>(header>>16);
 const u32 table_entries=(control&0x07FFU)+1U;
 const u8 bir=static_cast<u8>(table&7U);
 const u64 table_offset=table&~7ULL;
 if(!table_entries||bir>=bar_count||!bars[bir].valid||bars[bir].io_space||
    table_offset>0xFFFFFFFFFFFFFFFFULL-bars[bir].base) return false;
 const u64 table_physical=bars[bir].base+table_offset;
 const u64 page=table_physical&~(mm::virtual_memory::kPageSize-1);
 if(page>mm::virtual_memory::kPhysicalAddressMask) return false;
 const u64 offset=table_physical&(mm::virtual_memory::kPageSize-1);
 constexpr u64 virtual_base=0xFFFFC00000080000ULL;
 const bool two_pages=offset+16U>mm::virtual_memory::kPageSize;
 control=static_cast<u16>(control|(1U<<14));
 const u32 control_dword=read_config32(bus,slot,fn,cap&0xFCU);
 if(control_dword==0xFFFFFFFFU||!write_config32(bus,slot,fn,cap&0xFCU,
      (control_dword&0x0000FFFFU)|(static_cast<u32>(control)<<16))) return false;
 if(!mm::virtual_memory::map_kernel_mmio_page(virtual_base,page)) return false;
 if(two_pages&&(page+mm::virtual_memory::kPageSize>mm::virtual_memory::kPhysicalAddressMask||
    !mm::virtual_memory::map_kernel_mmio_page(virtual_base+mm::virtual_memory::kPageSize,
       page+mm::virtual_memory::kPageSize))) {
  (void)mm::virtual_memory::unmap_kernel_mmio_page(virtual_base);return false;
 }
 auto* entry=reinterpret_cast<volatile u32*>(virtual_base+offset);
 entry[3]=1U;
 entry[0]=0xFEE00000U|(destination<<12);
 entry[1]=0;
 entry[2]=vector;
 asm volatile("mfence" ::: "memory");
 entry[3]=0;
 (void)mm::virtual_memory::unmap_kernel_mmio_page(virtual_base);
 if(two_pages) (void)mm::virtual_memory::unmap_kernel_mmio_page(virtual_base+mm::virtual_memory::kPageSize);
 u32 command=read_config32(bus,slot,fn,4);
 if(command==0xFFFFFFFFU||!write_config32(bus,slot,fn,4,((command&0xFFFFU)|2U|(1U<<10)))) return false;
 control=static_cast<u16>((control|(1U<<15))&~(1U<<14));
 const u32 current=read_config32(bus,slot,fn,cap&0xFCU);
 return current!=0xFFFFFFFFU&&write_config32(bus,slot,fn,cap&0xFCU,
      (current&0x0000FFFFU)|(static_cast<u32>(control)<<16));
}
bool disable_msix(u8 bus,u8 slot,u8 fn) {
 u8 cap=0;if(!find_capability(bus,slot,fn,0x11,&cap)) return false;
 const u32 header=read_config32(bus,slot,fn,cap);if(header==0xFFFFFFFFU)return false;
 const u16 control=static_cast<u16>((header>>16)&~(1U<<15))|(1U<<14);
 const u32 old=read_config32(bus,slot,fn,cap&0xFCU);
 if(old==0xFFFFFFFFU||!write_config32(bus,slot,fn,cap&0xFCU,
      (old&0x0000FFFFU)|(static_cast<u32>(control)<<16))) return false;
 return set_intx_disabled(bus,slot,fn,false);
}
#endif
}
