#pragma once
#include <zenith/types.hpp>
namespace zenith::process::test {
struct __attribute__((packed)) Header {
    u8 ident[16]; u16 type, machine; u32 version; u64 entry, program_offset, section_offset;
    u32 flags; u16 header_size, program_entry_size, program_count, section_entry_size, section_count, section_names;
};
struct __attribute__((packed)) Program {
    u32 type, flags; u64 offset, virtual_address, physical_address, file_size, memory_size, alignment;
};
inline u64 build_smoke_elf(u8* output, u64 capacity) {
    constexpr u64 image_size = 8192;
    constexpr u64 user_entry = 0x0000008000000000ULL;
    constexpr u8 code[] = {
        0xB8,0x03,0x00,0x00,0x00, 0xCD,0x80,
        0x48,0x3D,0x01,0x00,0x01,0x00, 0x75,0x26,
        0xB8,0x05,0x00,0x00,0x00, 0xCD,0x80, 0x48,0x85,0xC0, 0x74,0x1A,
        0xB8,0x02,0x00,0x00,0x00, 0xCD,0x80, 0x48,0x85,0xC0, 0x75,0x0E,
        0xBF,0x00,0x00,0x00,0x00, 0xB8,0x04,0x00,0x00,0x00,
        0xCD,0x80, 0x0F,0x0B,
        0xBF,0x01,0x00,0x00,0x00, 0xB8,0x04,0x00,0x00,0x00,
        0xCD,0x80, 0x0F,0x0B
    };
    if (!output || capacity < image_size) return 0;
    for (u64 i=0;i<image_size;++i) output[i]=0;
    auto* h=reinterpret_cast<Header*>(output);
    h->ident[0]=0x7F;h->ident[1]='E';h->ident[2]='L';h->ident[3]='F';
    h->ident[4]=2;h->ident[5]=1;h->ident[6]=1;
    h->type=2;h->machine=62;h->version=1;h->entry=user_entry;
    h->program_offset=sizeof(Header);h->header_size=sizeof(Header);
    h->program_entry_size=sizeof(Program);h->program_count=1;
    auto* p=reinterpret_cast<Program*>(output+sizeof(Header));
    p->type=1;p->flags=5;p->offset=4096;p->virtual_address=user_entry;
    p->file_size=sizeof(code);p->memory_size=4096;p->alignment=4096;
    for (u64 i=0;i<sizeof(code);++i) output[4096+i]=code[i];
    return image_size;
}
}
