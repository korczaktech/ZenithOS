#pragma once
#include <zenith/types.hpp>
namespace zenith::arch::x86_64 {
struct PhysicalAddress { u64 value; constexpr explicit PhysicalAddress(u64 v=0):value(v){} constexpr bool is_aligned(u64 a)const{return a!=0&&(a&(a-1))==0&&(value&(a-1))==0;} };
struct VirtualAddress { u64 value; constexpr explicit VirtualAddress(u64 v=0):value(v){} constexpr bool is_canonical_48bit()const{u64 upper=value>>48;bool sign=((value>>47)&1U)!=0;return sign?upper==0xFFFF:upper==0;} constexpr bool is_aligned(u64 a)const{return a!=0&&(a&(a-1))==0&&(value&(a-1))==0;} };
static_assert(sizeof(PhysicalAddress)==8); static_assert(sizeof(VirtualAddress)==8);
}