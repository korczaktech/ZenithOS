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


namespace {
bool aml_package_length(const u8* data,u64 available,u64* length,u8* encoded) {
    if(!data||!length||!encoded||!available) return false;
    const u8 lead=data[0];const u8 following=lead>>6;
    if(1U+following>available) return false;
    u64 value=0;
    if(!following) value=lead&0x3FU;
    else {
        value=lead&0x0FU;
        for(u8 i=0;i<following;++i) value|=static_cast<u64>(data[1+i])<<(4U+8U*i);
    }
    *length=value;*encoded=static_cast<u8>(1U+following);
    return value>=*encoded&&value<=available;
}
bool aml_name_matches(const u8* data,u64 available,u64* position,const char target[4]) {
    if(!data||!position||!target) return false;
    u64 pos=*position;
    if(pos<available&&data[pos]==0x5C) ++pos;
    while(pos<available&&data[pos]==0x5E) ++pos;
    u8 segments=1;
    if(pos<available&&data[pos]==0x00) { ++pos;segments=0; }
    else if(pos<available&&data[pos]==0x2E) { ++pos;segments=2; }
    else if(pos<available&&data[pos]==0x2F) {
        ++pos;if(pos>=available) return false;segments=data[pos++];
    }
    if(static_cast<u64>(segments)*4U>available-pos) return false;
    bool matches=false;
    for(u8 i=0;i<segments;++i) {
        const bool last=i+1U==segments;
        matches=last;
        if(last) for(u8 n=0;n<4;++n) if(data[pos+n]!=static_cast<u8>(target[n])) matches=false;
        pos+=4;
    }
    *position=pos;
    return matches;
}
bool aml_scalar(const u8* data,u64 limit,u64* position,AmlScalar* output) {
    if(!data||!position||!output||*position>=limit) return false;
    const u8 opcode=data[(*position)++];
    *output={};
    if(opcode==0x00||opcode==0x01||opcode==0xFF) {
        output->type=AmlScalarType::Integer;
        output->integer=opcode==0x00?0:opcode==0x01?1:0xFFFFFFFFFFFFFFFFULL;
        return true;
    }
    u8 bytes=0;
    if(opcode==0x0A) bytes=1;
    else if(opcode==0x0B) bytes=2;
    else if(opcode==0x0C) bytes=4;
    else if(opcode==0x0E) bytes=8;
    if(bytes) {
        if(*position+bytes>limit) return false;
        output->type=AmlScalarType::Integer;
        for(u8 i=0;i<bytes;++i) output->integer|=static_cast<u64>(data[(*position)++])<<(8U*i);
        return true;
    }
    if(opcode==0x0D) {
        output->type=AmlScalarType::String;
        u8 count=0;
        while(*position<limit&&data[*position]&&count<31)
            output->string[count++]=static_cast<char>(data[(*position)++]);
        if(*position>=limit||data[*position]!=0) return false;
        ++*position;output->string[count]=0;return true;
    }
    return false;
}
bool aml_value(const u8* data,u64 limit,u64* position,AmlPackage* output) {
    if(!data||!position||!output||*position>=limit) return false;
    if(data[*position]!=0x12) return false;
    ++*position;
    u64 package_length=0;u8 encoded=0;
    if(!aml_package_length(data+*position,limit-*position,&package_length,&encoded)) return false;
    const u64 package_start=*position;
    const u64 package_end=package_start+package_length;
    *position+=encoded;
    if(*position>=package_end) return false;
    const u8 count=data[(*position)++];
    if(count>16) return false;
    output->count=count;
    for(u8 i=0;i<count;++i)
        if(!aml_scalar(data,package_end,position,&output->elements[i])) return false;
    if(*position>package_end) return false;
    *position=package_end;
    return true;
}
Status find_aml_value(const void* table,u64 available,const char name[4],AmlPackage* output) {
    if(!table||!name||!output) return Status::InvalidArgument;
    SdtInfo info{};
    Status validation=validate_sdt(table,available,nullptr,&info);
    if(validation!=Status::Success) return validation;
    if(!equal(reinterpret_cast<const u8*>(table),"DSDT")&&
       !equal(reinterpret_cast<const u8*>(table),"SSDT")) return Status::BadSignature;
    const auto* bytes=static_cast<const u8*>(table);
    for(u64 offset=36;offset<info.length;++offset) {
        u64 name_position=0,value_position=0,limit=info.length;
        bool method=false,match=false;
        if(bytes[offset]==0x08) {
            name_position=offset+1;
            match=aml_name_matches(bytes,info.length,&name_position,name);
            value_position=name_position;
        } else if(bytes[offset]==0x14) {
            u64 package_length=0;u8 encoded=0;
            if(!aml_package_length(bytes+offset+1,info.length-offset-1,&package_length,&encoded))
                continue;
            const u64 package_start=offset+1;
            limit=package_start+package_length;
            name_position=package_start+encoded;
            match=aml_name_matches(bytes,limit,&name_position,name);
            if(name_position>=limit) continue;
            const u8 flags=bytes[name_position++];
            if(flags&7U) continue;
            value_position=name_position;
            method=true;
        } else continue;
        if(!match||value_position>=limit) continue;
        if(method) {
            if(bytes[value_position++]!=0xA4) continue;
        }
        AmlPackage parsed{};
        u64 value_cursor=value_position;
        if(aml_value(bytes,limit,&value_cursor,&parsed)) {
            *output=parsed;
            return Status::Success;
        }
        AmlScalar scalar{};
        value_cursor=value_position;
        if(aml_scalar(bytes,limit,&value_cursor,&scalar)) {
            parsed={};parsed.count=1;parsed.elements[0]=scalar;*output=parsed;
            return Status::Success;
        }
    }
    return Status::Unsupported;
}
void copy_aml_string(char output[32],const AmlScalar& value) {
    for(u32 i=0;i<32;++i) output[i]=value.type==AmlScalarType::String?value.string[i]:0;
}
}
Status evaluate_aml_method(const void* table,u64 available,const char name[4],AmlPackage* output) {
    return find_aml_value(table,available,name,output);
}
Status read_thermal_zone_temperature(const void* table,u64 available,u64* tenths_kelvin) {
    if(!tenths_kelvin) return Status::InvalidArgument;
    AmlPackage value{};
    const Status status=find_aml_value(table,available,"_TMP",&value);
    if(status!=Status::Success) return status;
    if(value.count!=1||value.elements[0].type!=AmlScalarType::Integer||
       value.elements[0].integer<2000||value.elements[0].integer>5000)
        return Status::Malformed;
    *tenths_kelvin=value.elements[0].integer;
    return Status::Success;
}
Status read_battery_info(const void* table,u64 available,BatteryInfo* output) {
    if(!output) return Status::InvalidArgument;
    AmlPackage value{};
    const Status status=find_aml_value(table,available,"_BIF",&value);
    if(status!=Status::Success) return status;
    if(value.count<13) return Status::Malformed;
    u32* fields[]={&output->power_unit,&output->design_capacity,&output->last_full_charge_capacity,
        &output->technology,&output->design_voltage,&output->warning_capacity,
        &output->low_capacity,&output->granularity1,&output->granularity2};
    for(u32 i=0;i<9;++i) {
        if(value.elements[i].type!=AmlScalarType::Integer||value.elements[i].integer>0xFFFFFFFFULL)
            return Status::Malformed;
        *fields[i]=static_cast<u32>(value.elements[i].integer);
    }
    for(u32 i=9;i<13;++i) if(value.elements[i].type!=AmlScalarType::String)
        return Status::Malformed;
    copy_aml_string(output->model_number,value.elements[9]);
    copy_aml_string(output->serial_number,value.elements[10]);
    copy_aml_string(output->battery_type,value.elements[11]);
    copy_aml_string(output->oem_info,value.elements[12]);
    return Status::Success;
}
Status read_battery_status(const void* table,u64 available,BatteryStatus* output) {
    if(!output) return Status::InvalidArgument;
    AmlPackage value{};
    const Status status=find_aml_value(table,available,"_BST",&value);
    if(status!=Status::Success) return status;
    if(value.count!=4) return Status::Malformed;
    u32* fields[]={&output->state,&output->present_rate,&output->remaining_capacity,&output->present_voltage};
    for(u32 i=0;i<4;++i) {
        if(value.elements[i].type!=AmlScalarType::Integer||value.elements[i].integer>0xFFFFFFFFULL)
            return Status::Malformed;
        *fields[i]=static_cast<u32>(value.elements[i].integer);
    }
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
