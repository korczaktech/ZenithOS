#include <zenith/arch/x86_64/registers.hpp>
#include <zenith/abi/boot_info.hpp>
#include <zenith/types.hpp>
namespace {
inline void debugcon_write(char c){constexpr zenith::u16 port=0x00E9;asm volatile("outb %0,%1"::"a"(c),"Nd"(port));}
void debugcon_write(const char* s){while(*s!='\\0')debugcon_write(*s++);}
[[noreturn]] void boot_failure(){debugcon_write("ZENITH_BOOTINFO_FAIL\\n");zenith::arch::x86_64::halt_forever();}
bool validate_boot_info(const zenith::abi::BootInfo* info){
 if(!info||info->magic!=zenith::abi::kBootInfoMagic||info->version_major!=zenith::abi::kBootInfoMajor||
    info->header_size!=sizeof(zenith::abi::BootInfo)||info->total_size<sizeof(zenith::abi::BootInfo))return false;
 if(!info->memory_map_address||!info->memory_map_count||info->memory_map_count>4096||
    info->memory_map_entry_size!=sizeof(zenith::abi::MemoryMapEntry))return false;
 if(!info->kernel_segments_address||!info->kernel_segment_count||info->kernel_segment_count>32)return false;
 auto* segments=reinterpret_cast<const zenith::abi::KernelSegment*>(info->kernel_segments_address);
 for(zenith::u32 i=0;i<info->kernel_segment_count;i++){
  if(!segments[i].virtual_address||!segments[i].physical_address||!segments[i].mapped_size)return false;
 }
 return true;
}
}
extern "C" zenith::u64 zenith_abi_test_target(zenith::u64 a,zenith::u64 b,zenith::u64 c){return a+b+c;}
extern "C" int zenith_abi_self_test();
extern "C" [[noreturn]] void kernel_main(void* boot_info){
 if(!validate_boot_info(static_cast<const zenith::abi::BootInfo*>(boot_info)))boot_failure();
 debugcon_write("ZENITH_BOOTINFO_PASS\\n");
 if(zenith_abi_self_test()==0)debugcon_write("ZENITH_ABI_PASS\\n");else debugcon_write("ZENITH_ABI_FAIL\\n");
 debugcon_write("ZENITH_KERNEL_ENTRY_READY\\n");
 zenith::arch::x86_64::halt_forever();
}
