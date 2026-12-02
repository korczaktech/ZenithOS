#pragma once
#include <zenith/types.hpp>
namespace zenith::process::elf {
inline constexpr u16 kMachineX86_64 = 62;
inline constexpr u32 kLoadSegment = 1;
inline constexpr u32 kFlagExecute = 1;
inline constexpr u32 kFlagWrite = 2;
struct Segment { u64 offset, virtual_address, file_size, memory_size, alignment; u32 flags; };
struct Image { u64 entry; Segment segments[16]; u32 segment_count; };
enum class Error : u8 { Success, InvalidArgument, Truncated, InvalidMagic, UnsupportedClass, UnsupportedEndian, UnsupportedType, UnsupportedMachine, InvalidHeader, TooManySegments, InvalidSegment, AddressRange, Overlap, WritableExecutable, InvalidEntry, DynamicLinkingUnsupported };
bool parse(const void* data, u64 size, Image* output, Error* error = nullptr);
}
