#pragma once
#include <stddef.h>
#include <zenith/types.hpp>
namespace zenith::abi {
inline constexpr u64 kBootInfoMagic=0x5A454E4954484249ULL; inline constexpr u16 kBootInfoMajor=1,kBootInfoMinor=0;
enum class MemoryType:u32 { Usable=0,Reserved=1,BootReclaimable=2,AcpiReclaimable=3,AcpiNvs=4,Mmio=5,Framebuffer=6,Kernel=7,Bootloader=8,PageTables=9,BadMemory=10 };
struct alignas(8) MemoryMapEntry {u64 base,length;MemoryType type;u32 attributes;u64 reserved;};
struct alignas(8) KernelSegment {u64 virtual_address,physical_address,mapped_size;u32 flags,alignment;};
struct alignas(8) FramebufferInfo {u64 physical_address,size;u32 width,height,pixels_per_scanline,pixel_format,red_mask,green_mask,blue_mask,reserved;};
struct alignas(8) CpuInfo {char vendor[12];u16 family,model,stepping,reserved;u64 feature_bits;};
struct alignas(8) BootInfo {u64 magic;u16 version_major,version_minor;u32 header_size;u64 total_size,flags,memory_map_address,memory_map_count;u32 memory_map_entry_size,kernel_segment_count;u64 kernel_segments_address,rsdp_physical_address;FramebufferInfo framebuffer;CpuInfo cpu;u64 command_line_address;u32 command_line_size,reserved;};
static_assert(sizeof(MemoryMapEntry)==32);static_assert(sizeof(KernelSegment)==32);static_assert(sizeof(FramebufferInfo)==48);static_assert(sizeof(CpuInfo)==32);static_assert(offsetof(BootInfo,framebuffer)==72);static_assert(offsetof(BootInfo,cpu)==120);static_assert(offsetof(BootInfo,command_line_address)==152);static_assert(sizeof(BootInfo)==168);
}