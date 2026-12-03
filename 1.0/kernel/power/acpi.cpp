#include <zenith/power/acpi.hpp>
namespace zenith::power::acpi {
namespace {
u32 le32(const u8* p) { return static_cast<u32>(p[0]) | (static_cast<u32>(p[1]) << 8) | (static_cast<u32>(p[2]) << 16) | (static_cast<u32>(p[3]) << 24); }
u64 le64(const u8* p) { return static_cast<u64>(le32(p)) | (static_cast<u64>(le32(p + 4)) << 32); }
bool equal(const u8* a, const char* b) { for (u32 i=0; i<4; ++i) if (a[i] != static_cast<u8>(b[i])) return false; return true; }
}
u8 checksum(const void* data, u64 size) { if (!data) return 0; const auto* p=static_cast<const u8*>(data); u8 sum=0; for(u64 i=0;i<size;++i) sum=static_cast<u8>(sum+p[i]); return sum; }
Status validate_rsdp(const void* data, u64 available, RsdpInfo* out) {
    if (!data || !out) return Status::InvalidArgument;
    if (available < 20) return Status::Truncated;
    const auto* p=static_cast<const u8*>(data);
    constexpr char signature[]="RSD PTR ";
    for (u32 i=0;i<8;++i) if (p[i] != static_cast<u8>(signature[i])) return Status::BadSignature;
    if (checksum(p,20)!=0) return Status::BadChecksum;
    const u8 revision=p[15]; const u32 length=revision>=2?(available>=36?le32(p+20):0):20;
    if (revision>=2 && (!length || length<36 || length>available)) return Status::Truncated;
    if (revision>=2 && checksum(p,length)!=0) return Status::BadChecksum;
    *out={revision,le32(p+16),revision>=2?le64(p+24):0,length};
    return Status::Success;
}
Status validate_sdt(const void* data, u64 available, const char* expected, SdtInfo* out) {
    if (!data || !out) return Status::InvalidArgument;
    if (available<36) return Status::Truncated;
    const auto* p=static_cast<const u8*>(data); const u32 length=le32(p+4);
    if (length<36) return Status::Malformed;
    if (length>available) return Status::Truncated;
    if (expected && !equal(p,expected)) return Status::BadSignature;
    if (checksum(p,length)!=0) return Status::BadChecksum;
    for(u32 i=0;i<4;++i) out->signature[i]=static_cast<char>(p[i]);
    out->signature[4]=0; out->length=length; out->revision=p[8];
    return Status::Success;
}
Status parse_madt(const void* data, u64 available, ProcessorCallback pcb, IoApicCallback icb, void* context, u32* pc, u32* ic) {
    if (!data || !pc || !ic) return Status::InvalidArgument;
    *pc=*ic=0; SdtInfo info{};
    Status status=validate_sdt(data,available,"APIC",&info);
    if(status!=Status::Success) return status;
    if(info.length<44) return Status::Malformed;
    const auto* p=static_cast<const u8*>(data); u64 offset=44;
    while(offset<info.length) {
        if(info.length-offset<2) return Status::Malformed;
        const u8 type=p[offset], length=p[offset+1];
        if(length<2 || length>info.length-offset) return Status::Malformed;
        if(type==0) {
            if(length<8) return Status::Malformed;
            const u32 flags=le32(p+offset+4);
            Processor cpu{p[offset+3],p[offset+2],(flags&3U)!=0};
            if(pcb && !pcb(context,cpu)) return Status::Malformed;
            ++*pc;
        } else if(type==1) {
            if(length<12) return Status::Malformed;
            IoApic io{p[offset+2],le32(p+offset+4),le32(p+offset+8)};
            if(icb && !icb(context,io)) return Status::Malformed;
            ++*ic;
        } else if(type==9) {
            if(length<16) return Status::Malformed;
            const u32 flags=le32(p+offset+8);
            Processor cpu{le32(p+offset+4),le32(p+offset+12),(flags&3U)!=0};
            if(pcb && !pcb(context,cpu)) return Status::Malformed;
            ++*pc;
        }
        offset+=length;
    }
    return Status::Success;
}
Status parse_fadt(const void* data, u64 available, FadtInfo* out) {
    if (!data || !out) return Status::InvalidArgument;
    SdtInfo info{};
    const Status status = validate_sdt(data, available, "FACP", &info);
    if (status != Status::Success) return status;
    if (info.length < 129) return Status::Truncated;
    const auto* p = static_cast<const u8*>(data);
    const u32 flags = le32(p + 112);
    const u8* gas = p + 116;
    GenericAddress reg{gas[0], gas[1], gas[2], gas[3], le64(gas + 4)};
    const bool supported = (flags & (1U << 10)) != 0;
    if (supported && (reg.address_space > 1 || !reg.address || reg.bit_offset != 0 ||
        (reg.bit_width != 8 && reg.bit_width != 16 && reg.bit_width != 32 && reg.bit_width != 64) ||
        reg.access_size > 4)) return Status::Malformed;
    *out = {reg, p[128], supported};
    return Status::Success;
}

Status execute_platform_reset(const FadtInfo& fadt) {
    if (!fadt.reset_supported) return Status::Malformed;
    const auto& reg = fadt.reset_register;
    if (reg.address_space != 1) return Status::Unsupported;
    if (!reg.address || reg.address > 0xFFFF || reg.bit_offset != 0)
        return Status::Malformed;
    if (reg.access_size != 0) {
        const u8 expected = reg.access_size == 1 ? 8 : reg.access_size == 2 ? 16 :
                            reg.access_size == 3 ? 32 : reg.access_size == 4 ? 64 : 0;
        if (!expected || expected != reg.bit_width) return Status::Malformed;
    }
    switch (reg.bit_width) {
        case 8: {
            const u8 value = fadt.reset_value;
            const u16 port = static_cast<u16>(reg.address);
            asm volatile("outb %0, %w1" :: "a"(value), "Nd"(port) : "memory");
            return Status::Success;
        }
        case 16: {
            const u16 value = fadt.reset_value;
            const u16 port = static_cast<u16>(reg.address);
            asm volatile("outw %0, %w1" :: "a"(value), "Nd"(port) : "memory");
            return Status::Success;
        }
        case 32: {
            const u32 value = fadt.reset_value;
            const u16 port = static_cast<u16>(reg.address);
            asm volatile("outl %0, %w1" :: "a"(value), "Nd"(port) : "memory");
            return Status::Success;
        }
        default: return Status::Unsupported;
    }
}
Status request_reset(const FadtInfo& fadt, RegisterWriteCallback writer, void* context) {
    if (!writer) return Status::InvalidArgument;
    if (!fadt.reset_supported) return Status::Malformed;
    const auto& reg = fadt.reset_register;
    if (reg.address_space > 1 || !reg.address || reg.bit_offset != 0 ||
        (reg.bit_width != 8 && reg.bit_width != 16 && reg.bit_width != 32 && reg.bit_width != 64))
        return Status::Malformed;
    if (!writer(context, reg, fadt.reset_value)) return Status::Malformed;
    return Status::Success;
}

}
