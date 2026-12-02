#include <zenith/abi/boot_info.hpp>
#include <zenith/abi/status.hpp>
#include <zenith/arch/x86_64/address.hpp>
using namespace zenith;
extern "C" u64 zenith_abi_test_target(u64 a,u64 b,u64 c){return a+b+c;}
extern "C" int zenith_abi_self_test();
int main(){using arch::x86_64::PhysicalAddress;using arch::x86_64::VirtualAddress;if(zenith_abi_self_test()!=0)return 1;if(!VirtualAddress(0xFFFFFFFF80000000ULL).is_canonical_48bit())return 2;if(VirtualAddress(0x0000800000000000ULL).is_canonical_48bit())return 3;if(!PhysicalAddress(0x2000).is_aligned(0x1000))return 4;if(PhysicalAddress(0x2100).is_aligned(0x1000))return 5;if(PhysicalAddress(0x2000).is_aligned(3))return 9;if(VirtualAddress(0x2000).is_aligned(3))return 10;if(!abi::succeeded(abi::Status::Success))return 6;if(abi::succeeded(abi::Status::InternalError))return 7;if(abi::kBootInfoMagic!=0x5A454E4954484249ULL)return 8;return 0;}