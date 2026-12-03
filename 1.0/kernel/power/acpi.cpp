#include <zenith/power/acpi.hpp>
#include <zenith/mm/virtual.hpp>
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
    GenericAddress pm1a{};
    GenericAddress pm1b{};
    const u8 control_length = info.length > 89 ? p[89] : 0;
    const u32 legacy_a = info.length >= 68 ? le32(p + 64) : 0;
    const u32 legacy_b = info.length >= 72 ? le32(p + 68) : 0;
    if (control_length >= 2 && control_length <= 4) {
        const u8 width = static_cast<u8>(control_length * 8U);
        const u8 access = control_length == 2 ? 2 : control_length == 4 ? 3 : 0;
        if (legacy_a) pm1a = {1, width, 0, access, legacy_a};
        if (legacy_b) pm1b = {1, width, 0, access, legacy_b};
    }
    if (info.length >= 184) {
        const u8* extended_a = p + 172;
        if (extended_a[0] <= 1 && extended_a[1] >= 16 && extended_a[2] == 0) {
            const GenericAddress gas{extended_a[0],extended_a[1],extended_a[2],
                                     extended_a[3],le64(extended_a+4)};
            if (gas.address) pm1a = gas;
        }
    }
    if (info.length >= 196) {
        const u8* extended_b = p + 184;
        if (extended_b[0] <= 1 && extended_b[1] >= 16 && extended_b[2] == 0) {
            const GenericAddress gas{extended_b[0],extended_b[1],extended_b[2],
                                     extended_b[3],le64(extended_b+4)};
            if (gas.address) pm1b = gas;
        }
    }
    const bool sleep_supported = pm1a.address != 0 && pm1a.address_space == 1 &&
                                 pm1a.bit_width >= 16 && pm1a.bit_offset == 0;
    u64 dsdt_address=info.length>=148?le64(p+140):0;
    if(!dsdt_address) dsdt_address=le32(p+40);
    *out = {reg, p[128], supported, pm1a, pm1b, control_length, sleep_supported, dsdt_address};
    return Status::Success;
}


Status parse_s5_sleep_types(const void* data,u64 available,u8* type_a,u8* type_b) {
    if(!data||!type_a||!type_b) return Status::InvalidArgument;
    SdtInfo info{};
    const Status validation=validate_sdt(data,available,"DSDT",&info);
    if(validation!=Status::Success) return validation;
    const auto* p=static_cast<const u8*>(data);
    for(u64 i=36;i+7<info.length;++i) {
        if(p[i]!=0x08) continue;
        u64 name=i+1;
        if(name<info.length&&p[name]==0x5C) ++name;
        if(name+5>=info.length||p[name]!='_'||p[name+1]!='S'||p[name+2]!='5'||p[name+3]!='_') continue;
        u64 pos=name+4;
        if(p[pos++]!=0x12||pos>=info.length) continue;
        const u64 package_length_start=pos;
        const u8 lead=p[pos++];
        const u8 following=lead>>6;
        u64 package_length=0;
        if(following==0) package_length=lead&0x3FU;
        else {
            package_length=lead&0x0FU;
            if(pos+following>info.length) continue;
            for(u8 n=0;n<following;++n) package_length|=static_cast<u64>(p[pos++])<<(4U+8U*n);
        }
        if(package_length<pos-package_length_start||package_length_start+package_length>info.length||pos>=info.length) continue;
        const u64 package_end=package_length_start+package_length;
        const u8 elements=p[pos++];
        if(elements<2) continue;
        auto read_integer=[&](u64* value)->bool {
            if(!value||pos>=package_end) return false;
            const u8 opcode=p[pos++];
            if(opcode==0x00) { *value=0; return true; }
            if(opcode==0x01) { *value=1; return true; }
            if(opcode==0xFF) { *value=0xFFFFFFFFFFFFFFFFULL; return true; }
            u8 bytes=0;
            if(opcode==0x0A) bytes=1;
            else if(opcode==0x0B) bytes=2;
            else if(opcode==0x0C) bytes=4;
            else if(opcode==0x0E) bytes=8;
            else return false;
            if(pos+bytes>package_end) return false;
            *value=0;
            for(u8 n=0;n<bytes;++n) *value|=static_cast<u64>(p[pos++])<<(8U*n);
            return true;
        };
        u64 a=0,b=0;
        if(!read_integer(&a)||!read_integer(&b)||a>7||b>7) continue;
        *type_a=static_cast<u8>(a); *type_b=static_cast<u8>(b);
        return Status::Success;
    }
    return Status::Unsupported;
}

Status execute_platform_reset(const FadtInfo& fadt) {
    if (!fadt.reset_supported) return Status::Malformed;
    const auto& reg = fadt.reset_register;
    if (!reg.address || reg.bit_offset != 0) return Status::Malformed;
    if (reg.access_size != 0) {
        const u8 expected = reg.access_size == 1 ? 8 : reg.access_size == 2 ? 16 :
                            reg.access_size == 3 ? 32 : reg.access_size == 4 ? 64 : 0;
        if (!expected || expected != reg.bit_width) return Status::Malformed;
    }
    if (reg.address_space == 1) {
        if (reg.address > 0xFFFF) return Status::Malformed;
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
    if (reg.address_space != 0 || reg.address > mm::virtual_memory::kPhysicalAddressMask)
        return Status::Unsupported;
    if (reg.bit_width != 8 && reg.bit_width != 16 && reg.bit_width != 32)
        return Status::Unsupported;
    const u64 access_bytes=reg.bit_width/8;
    if((reg.address&(access_bytes-1))!=0) return Status::Malformed;
    constexpr u64 virtual_base=0xFFFFC00000020000ULL;
    const u64 physical_page=reg.address&~(mm::virtual_memory::kPageSize-1);
    const u64 offset=reg.address&(mm::virtual_memory::kPageSize-1);
    const bool needs_second=offset+access_bytes>mm::virtual_memory::kPageSize;
    if(!mm::virtual_memory::map_kernel_mmio_page(virtual_base,physical_page))
        return Status::Malformed;
    if(needs_second&&!mm::virtual_memory::map_kernel_mmio_page(
            virtual_base+mm::virtual_memory::kPageSize,physical_page+mm::virtual_memory::kPageSize)) {
        (void)mm::virtual_memory::unmap_kernel_mmio_page(virtual_base);
        return Status::Malformed;
    }
    volatile u8* address=reinterpret_cast<volatile u8*>(virtual_base+offset);
    switch(reg.bit_width) {
        case 8: *address=static_cast<u8>(fadt.reset_value); break;
        case 16: *reinterpret_cast<volatile u16*>(address)=static_cast<u16>(fadt.reset_value); break;
        case 32: *reinterpret_cast<volatile u32*>(address)=static_cast<u32>(fadt.reset_value); break;
        default: break;
    }
    asm volatile("mfence" ::: "memory");
    if(needs_second) (void)mm::virtual_memory::unmap_kernel_mmio_page(virtual_base+mm::virtual_memory::kPageSize);
    (void)mm::virtual_memory::unmap_kernel_mmio_page(virtual_base);
    return Status::Success;
}

Status request_shutdown(const FadtInfo& fadt, u8 type_a, u8 type_b,
                        RegisterReadCallback reader, RegisterWriteCallback writer,
                        void* context) {
    if (!reader || !writer || type_a > 7 || type_b > 7) return Status::InvalidArgument;
    if (!fadt.sleep_control_supported) return Status::Unsupported;
    auto write_sleep = [&](const GenericAddress& reg, u8 type) -> Status {
        if (!reg.address) return Status::Success;
        if (reg.address_space != 1 || reg.address > 0xFFFF || reg.bit_width < 16 ||
            reg.bit_offset != 0) return Status::Unsupported;
        u64 current = 0;
        if (!reader(context, reg, &current)) return Status::Malformed;
        const u64 value = (current & ~(7ULL << 10)) |
                          (static_cast<u64>(type) << 10) | (1ULL << 13);
        return writer(context, reg, value) ? Status::Success : Status::Malformed;
    };
    const Status secondary = write_sleep(fadt.pm1b_control, type_b);
    if (secondary != Status::Success) return secondary;
    return write_sleep(fadt.pm1a_control, type_a);
}


Status read_pm1_control(const GenericAddress& reg,u16* output) {
    if(!output||!reg.address||reg.bit_offset!=0||reg.bit_width!=16||
       (reg.access_size!=0&&reg.access_size!=2)) return Status::Malformed;
    if(reg.address_space==1) {
        if(reg.address>0xFFFF) return Status::Malformed;
        asm volatile("inw %1,%0":"=a"(*output):"Nd"(static_cast<u16>(reg.address)));
        return Status::Success;
    }
    if(reg.address_space!=0||reg.address>mm::virtual_memory::kPhysicalAddressMask||
       (reg.address&1U)) return Status::Unsupported;
    constexpr u64 virtual_base=0xFFFFC00000030000ULL;
    const u64 page=reg.address&~(mm::virtual_memory::kPageSize-1);
    const u64 offset=reg.address&(mm::virtual_memory::kPageSize-1);
    if(offset+sizeof(u16)>mm::virtual_memory::kPageSize) return Status::Malformed;
    if(!mm::virtual_memory::map_kernel_mmio_page(virtual_base,page)) return Status::Malformed;
    *output=*reinterpret_cast<volatile u16*>(virtual_base+offset);
    (void)mm::virtual_memory::unmap_kernel_mmio_page(virtual_base);
    return Status::Success;
}
Status write_pm1_control(const GenericAddress& reg,u16 value) {
    if(!reg.address||reg.bit_offset!=0||reg.bit_width!=16||
       (reg.access_size!=0&&reg.access_size!=2)) return Status::Malformed;
    if(reg.address_space==1) {
        if(reg.address>0xFFFF) return Status::Malformed;
        asm volatile("outw %0,%1"::"a"(value),"Nd"(static_cast<u16>(reg.address)):"memory");
        return Status::Success;
    }
    if(reg.address_space!=0||reg.address>mm::virtual_memory::kPhysicalAddressMask||
       (reg.address&1U)) return Status::Unsupported;
    constexpr u64 virtual_base=0xFFFFC00000030000ULL;
    const u64 page=reg.address&~(mm::virtual_memory::kPageSize-1);
    const u64 offset=reg.address&(mm::virtual_memory::kPageSize-1);
    if(offset+sizeof(u16)>mm::virtual_memory::kPageSize) return Status::Malformed;
    if(!mm::virtual_memory::map_kernel_mmio_page(virtual_base,page)) return Status::Malformed;
    *reinterpret_cast<volatile u16*>(virtual_base+offset)=value;
    asm volatile("mfence" ::: "memory");
    (void)mm::virtual_memory::unmap_kernel_mmio_page(virtual_base);
    return Status::Success;
}

Status execute_platform_shutdown(const FadtInfo& fadt, u8 type_a, u8 type_b) {
    if (type_a > 7 || type_b > 7) return Status::InvalidArgument;
    if (!fadt.sleep_control_supported) return Status::Unsupported;
    auto write_sleep = [](const GenericAddress& reg, u8 type) -> Status {
        if (!reg.address) return Status::Success;
        u16 current=0;
        const Status read_status=read_pm1_control(reg,&current);
        if(read_status!=Status::Success) return read_status;
        const u16 value=static_cast<u16>((current&~(7U<<10))|
                                         (static_cast<u16>(type)<<10)|(1U<<13));
        return write_pm1_control(reg,value);
    };
    const Status secondary = write_sleep(fadt.pm1b_control, type_b);
    if (secondary != Status::Success) return secondary;
    return write_sleep(fadt.pm1a_control, type_a);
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
