#include <zenith/arch/x86_64/registers.hpp>
#include <zenith/types.hpp>
namespace { inline void debugcon_write(char c){constexpr zenith::u16 port=0x00E9;asm volatile("outb %0,%1"::"a"(c),"Nd"(port));} void debugcon_write(const char* s){while(*s!='\0')debugcon_write(*s++);} }
extern "C" zenith::u64 zenith_abi_test_target(zenith::u64 a,zenith::u64 b,zenith::u64 c){return a+b+c;}
extern "C" int zenith_abi_self_test();
extern "C" [[noreturn]] void kernel_main(void* boot_info){(void)boot_info;if(zenith_abi_self_test()==0)debugcon_write("ZENITH_ABI_PASS\n");else debugcon_write("ZENITH_ABI_FAIL\n");debugcon_write("ZENITH_KERNEL_ENTRY_READY\n");zenith::arch::x86_64::halt_forever();}