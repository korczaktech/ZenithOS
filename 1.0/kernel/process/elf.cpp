#include <zenith/process/elf.hpp>
namespace zenith::process::elf {
namespace {
struct __attribute__((packed)) Header {
    u8 ident[16]; u16 type, machine; u32 version; u64 entry, program_offset, section_offset;
    u32 flags; u16 header_size, program_entry_size, program_count, section_entry_size, section_count, section_names;
};
struct __attribute__((packed)) Program {
    u32 type, flags; u64 offset, virtual_address, physical_address, file_size, memory_size, alignment;
};
static_assert(sizeof(Header) == 64);
static_assert(sizeof(Program) == 56);
bool add_overflow(u64 a, u64 b, u64& out) { out = a + b; return out < a; }
bool user_range(u64 start, u64 size, u64& end) {
    if (!size || add_overflow(start, size, end)) return false;
    const u64 last = end - 1;
    return (start >> 47) == 0 && (last >> 47) == 0 &&
           ((start >> 39) & 0x1FF) >= 1 && ((last >> 39) & 0x1FF) <= 255;
}
}
bool parse(const void* data, u64 size, Image* output, Error* error) {
    auto fail = [error](Error value) { if (error) *error = value; return false; };
    if (!data || !output) return fail(Error::InvalidArgument);
    *output = {};
    if (size < sizeof(Header)) return fail(Error::Truncated);
    const auto* bytes = static_cast<const u8*>(data);
    const auto* header = reinterpret_cast<const Header*>(bytes);
    if (header->ident[0] != 0x7F || header->ident[1] != 'E' ||
        header->ident[2] != 'L' || header->ident[3] != 'F') return fail(Error::InvalidMagic);
    if (header->ident[4] != 2 || header->header_size != sizeof(Header)) return fail(Error::UnsupportedClass);
    if (header->ident[5] != 1) return fail(Error::UnsupportedEndian);
    if (header->type != 2) return fail(Error::UnsupportedType);
    if (header->machine != kMachineX86_64 || header->version != 1) return fail(Error::UnsupportedMachine);
    if (header->program_entry_size != sizeof(Program) || !header->program_count ||
        header->program_count > 128) return fail(Error::InvalidHeader);
    u64 table_bytes = static_cast<u64>(header->program_count) * sizeof(Program), table_end = 0;
    if (add_overflow(header->program_offset, table_bytes, table_end) || table_end > size)
        return fail(Error::Truncated);
    bool entry_executable = false;
    for (u32 i = 0; i < header->program_count; ++i) {
        const auto* program = reinterpret_cast<const Program*>(
            bytes + header->program_offset + static_cast<u64>(i) * sizeof(Program));
        if (program->type == 2 || program->type == 3)
            return fail(Error::DynamicLinkingUnsupported);
        if (program->type != kLoadSegment) continue;
        if (output->segment_count == 16) return fail(Error::TooManySegments);
        u64 file_end = 0, memory_end = 0;
        if (!program->memory_size || program->memory_size < program->file_size ||
            add_overflow(program->offset, program->file_size, file_end) || file_end > size ||
            add_overflow(program->virtual_address, program->memory_size, memory_end))
            return fail(Error::InvalidSegment);
        if (!user_range(program->virtual_address, program->memory_size, memory_end))
            return fail(Error::AddressRange);
        if (program->alignment > 1 &&
            ((program->alignment & (program->alignment - 1)) ||
             (program->virtual_address % program->alignment) !=
             (program->offset % program->alignment))) return fail(Error::InvalidSegment);
        if ((program->virtual_address & 4095ULL) != (program->offset & 4095ULL))
            return fail(Error::InvalidSegment);
        if ((program->flags & (kFlagWrite | kFlagExecute)) ==
            (kFlagWrite | kFlagExecute)) return fail(Error::WritableExecutable);
        const u64 begin_page = program->virtual_address & ~4095ULL;
        const u64 end_page = (memory_end + 4095ULL) & ~4095ULL;
        if (end_page < memory_end) return fail(Error::AddressRange);
        for (u32 j = 0; j < output->segment_count; ++j) {
            const auto& prior = output->segments[j];
            const u64 prior_end = (prior.virtual_address + prior.memory_size + 4095ULL) & ~4095ULL;
            const u64 prior_begin = prior.virtual_address & ~4095ULL;
            if (begin_page < prior_end && prior_begin < end_page) return fail(Error::Overlap);
        }
        output->segments[output->segment_count++] = {
            program->offset, program->virtual_address, program->file_size,
            program->memory_size, program->alignment, program->flags
        };
        if ((program->flags & kFlagExecute) &&
            header->entry >= program->virtual_address && header->entry < memory_end)
            entry_executable = true;
    }
    if (!output->segment_count) return fail(Error::InvalidSegment);
    if (!entry_executable) return fail(Error::InvalidEntry);
    output->entry = header->entry;
    if (error) *error = Error::Success;
    return true;
}
}
