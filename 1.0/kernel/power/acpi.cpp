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
struct AmlRegion { char name[4];u8 space;u64 base,length; };
struct AmlField { char name[4];u8 space,bit_offset,bit_width;u64 address; };
struct AmlNamespace { AmlRegion regions[32];u8 region_count;AmlField fields[64];u8 field_count; };
bool aml_decode_field_length(const u8* data,u64 available,u64* bits,u8* encoded) {
    if(!data||!available||!bits||!encoded) return false;
    const u8 lead=data[0],following=lead>>6;
    if(1U+following>available) return false;
    u64 value=following?(lead&0x0FU):(lead&0x3FU);
    for(u8 i=0;i<following;++i) value|=static_cast<u64>(data[1+i])<<(4U+8U*i);
    *bits=value;*encoded=static_cast<u8>(1U+following);
    return true;
}
bool aml_read_name(const u8* data,u64 limit,u64* position,char output[4]) {
    if(!data||!position||!output) return false;
    u64 pos=*position;
    if(pos<limit&&data[pos]==0x5C) ++pos;
    while(pos<limit&&data[pos]==0x5E) ++pos;
    if(pos>=limit) return false;
    u8 segments=1;
    if(data[pos]==0x2E) { ++pos;segments=2; }
    else if(data[pos]==0x2F) { ++pos;if(pos>=limit)return false;segments=data[pos++]; }
    else if(data[pos]==0x00) { ++pos;segments=0; }
    if(!segments||static_cast<u64>(segments)*4U>limit-pos) return false;
    for(u32 n=0;n<4;++n) output[n]=0;
    for(u8 i=0;i<segments;++i) {
        if(i+1U==segments) for(u32 n=0;n<4;++n) output[n]=static_cast<char>(data[pos+n]);
        pos+=4;
    }
    *position=pos;
    return true;
}
bool aml_collect_namespace(const u8* bytes,u64 length,AmlNamespace* space) {
    if(!bytes||!space) return false;
    *space={};
    for(u64 offset=36;offset+2<length;++offset) {
        if(bytes[offset]==0x5B&&bytes[offset+1]==0x80) {
            u64 pos=offset+2;char name[4]{};
            if(!aml_read_name(bytes,length,&pos,name)||pos>=length) continue;
            const u8 address_space=bytes[pos++];
            AmlScalar base{},region_length{};
            if(!aml_scalar(bytes,length,&pos,&base)||!aml_scalar(bytes,length,&pos,&region_length)||
               base.type!=AmlScalarType::Integer||region_length.type!=AmlScalarType::Integer||
               !region_length.integer||region_length.integer>0x1FFFFFFFFFFFFFFFULL) continue;
            if(space->region_count>=32) return false;
            AmlRegion& region=space->regions[space->region_count++];
            for(u32 n=0;n<4;++n) region.name[n]=name[n];
            region.space=address_space;region.base=base.integer;region.length=region_length.integer;
            offset=pos-1;
            continue;
        }
        if(bytes[offset]!=0x5B||bytes[offset+1]!=0x81) continue;
        const u64 package_start=offset+2;u64 package_length=0;u8 encoded=0;
        if(!aml_package_length(bytes+package_start,length-package_start,&package_length,&encoded)) continue;
        const u64 package_end=package_start+package_length;
        u64 pos=package_start+encoded;char region_name[4]{};
        if(!aml_read_name(bytes,package_end,&pos,region_name)||pos>=package_end) continue;
        ++pos; // FieldFlags
        AmlRegion* region=nullptr;
        for(u8 i=0;i<space->region_count;++i) {
            bool match=true;for(u32 n=0;n<4;++n) if(space->regions[i].name[n]!=region_name[n]) match=false;
            if(match) { region=&space->regions[i];break; }
        }
        u64 bit_offset=0;
        while(pos<package_end) {
            const u8 opcode=bytes[pos];
            if(opcode==0x00) {
                ++pos;u64 bits=0;u8 count=0;
                if(!aml_decode_field_length(bytes+pos,package_end-pos,&bits,&count)) break;
                pos+=count;if(bits>0xFFFFFFFFULL-bit_offset) break;bit_offset+=bits;continue;
            }
            if(opcode==0x01) { if(package_end-pos<3) break;pos+=3;continue; }
            if(opcode==0x02) break; // ConnectField requires Buffer/ResourceTemplate evaluation.
            if(opcode==0x03) { if(package_end-pos<4) break;pos+=4;continue; }
            if(package_end-pos<5) break;
            char field_name[4];for(u32 n=0;n<4;++n) field_name[n]=static_cast<char>(bytes[pos+n]);
            pos+=4;u64 bits=0;u8 count=0;
            if(!aml_decode_field_length(bytes+pos,package_end-pos,&bits,&count)) break;
            pos+=count;
            if(region&&bits&&bits<=64&&bit_offset<=region->length*8U&&
               bits<=region->length*8U-bit_offset&&space->field_count<64&&
               region->base<=0xFFFFFFFFFFFFFFFFULL-(bit_offset>>3)) {
                AmlField& field=space->fields[space->field_count++];
                for(u32 n=0;n<4;++n) field.name[n]=field_name[n];
                field.space=region->space;
                field.address=region->base+(bit_offset>>3);
                field.bit_offset=static_cast<u8>(bit_offset&7U);
                field.bit_width=static_cast<u8>(bits);
            }
            if(region&&bits&&bits<=64&&space->field_count>=64) return false;
            if(bits>0xFFFFFFFFULL-bit_offset) break;
            bit_offset+=bits;
        }
        offset=package_end-1;
    }
    return true;
}
bool aml_read_field(const AmlNamespace& space,const AmlIo* io,const char name[4],AmlScalar* output) {
    if(!io||!io->read||!name||!output) return false;
    for(u8 i=0;i<space.field_count;++i) {
        const AmlField& field=space.fields[i];bool match=true;
        for(u32 n=0;n<4;++n) if(field.name[n]!=name[n]) match=false;
        if(!match) continue;
        u64 value=0;
        if(!io->read(io->context,field.space,field.address,field.bit_offset,field.bit_width,&value))
            return false;
        *output={};output->type=AmlScalarType::Integer;output->integer=value;
        return true;
    }
    return false;
}
bool aml_eval_target(const u8* bytes,u64 limit,u64* position,u8* local_index) {
    if(!bytes||!position||*position>=limit||!local_index) return false;
    const u8 opcode=bytes[*position];
    if(opcode==0x00) { ++*position;*local_index=0xFF;return true; }
    if(opcode>=0x60&&opcode<=0x67) { ++*position;*local_index=static_cast<u8>(opcode-0x60);return true; }
    return false;
}
bool aml_eval_term(const u8* bytes,u64 limit,u64* position,const AmlNamespace& space,
                   const AmlIo* io,AmlScalar locals[8],AmlScalar* scalar,AmlPackage* package) {
    if(!bytes||!position||*position>=limit||!scalar||!package||!locals) return false;
    const u8 opcode=bytes[*position];
    *package={};
    if(opcode==0x12) {
        ++*position;u64 length=0;u8 encoded=0;
        if(!aml_package_length(bytes+*position,limit-*position,&length,&encoded)) return false;
        const u64 start=*position,end=start+length;
        *position+=encoded;if(*position>=end) return false;
        const u8 count=bytes[(*position)++];if(count>16) return false;
        package->count=count;
        for(u8 i=0;i<count;++i) {
            AmlPackage nested{};AmlScalar value{};
            if(!aml_eval_term(bytes,end,position,space,io,locals,&value,&nested)||nested.count) return false;
            package->elements[i]=value;
        }
        if(*position>end) return false;
        *position=end;*scalar={};return true;
    }
    if(opcode>=0x60&&opcode<=0x67) {
        *scalar=locals[opcode-0x60];++*position;return true;
    }
    if(opcode==0x72||opcode==0x74||opcode==0x77||opcode==0x78||
       opcode==0x79||opcode==0x7A||opcode==0x7B||opcode==0x7D||
       opcode==0x7F||opcode==0x80) {
        ++*position;AmlScalar left{},right{};AmlPackage nested{};
        if(!aml_eval_term(bytes,limit,position,space,io,locals,&left,&nested)||
           nested.count||left.type!=AmlScalarType::Integer) return false;
        u64 result=0;
        if(opcode==0x80) result=~left.integer;
        else {
            if(!aml_eval_term(bytes,limit,position,space,io,locals,&right,&nested)||
               nested.count||right.type!=AmlScalarType::Integer) return false;
            switch(opcode) {
                case 0x72: result=left.integer+right.integer;break;
                case 0x74: result=left.integer-right.integer;break;
                case 0x77: result=left.integer*right.integer;break;
                case 0x78:
                    if(!right.integer) return false;
                    result=left.integer/right.integer;
                    break;
                case 0x79: result=right.integer<64?(left.integer<<right.integer):0;break;
                case 0x7A: result=right.integer<64?(left.integer>>right.integer):0;break;
                case 0x7B: result=left.integer&right.integer;break;
                case 0x7D: result=left.integer|right.integer;break;
                case 0x7F: result=left.integer^right.integer;break;
                default:return false;
            }
        }
        u8 target=0xFF;
        if(!aml_eval_target(bytes,limit,position,&target)) return false;
        *scalar={};scalar->type=AmlScalarType::Integer;scalar->integer=result;
        if(target<8) locals[target]=*scalar;
        return true;
    }
    if(opcode==0x00||opcode==0x01||opcode==0xFF||opcode==0x0A||opcode==0x0B||
       opcode==0x0C||opcode==0x0E||opcode==0x0D) {
        if(!aml_scalar(bytes,limit,position,scalar)) return false;
        return true;
    }
    char name[4]{};u64 name_pos=*position;
    if(!aml_read_name(bytes,limit,&name_pos,name)||
       !aml_read_field(space,io,name,scalar)) return false;
    *position=name_pos;return true;
}
bool aml_eval_method_body(const u8* bytes,u64 start,u64 end,const AmlNamespace& space,
                          const AmlIo* io,AmlPackage* output) {
    u64 pos=start;AmlScalar locals[8]{};
    for(auto& local:locals) { local.type=AmlScalarType::Integer;local.integer=0; }
    while(pos<end) {
        const u8 opcode=bytes[pos++];
        if(opcode==0xA4) {
            AmlScalar scalar{};AmlPackage package{};
            if(!aml_eval_term(bytes,end,&pos,space,io,locals,&scalar,&package)) return false;
            if(package.count) *output=package;
            else { *output={};output->count=1;output->elements[0]=scalar; }
            return true;
        }
        if(opcode==0x70) {
            AmlScalar value{};AmlPackage package{};
            if(!aml_eval_term(bytes,end,&pos,space,io,locals,&value,&package)||package.count) return false;
            u8 target=0xFF;
            if(!aml_eval_target(bytes,end,&pos,&target)) return false;
            if(target<8) locals[target]=value;
            continue;
        }
        if(opcode==0xA3) continue;
        return false;
    }
    return false;
}
Status evaluate_aml_dynamic(const void* table,u64 available,const char name[4],
                             const AmlIo* io,AmlPackage* output) {
    if(!table||!name||!io||!io->read||!output) return Status::InvalidArgument;
    SdtInfo info{};
    const Status validation=validate_sdt(table,available,nullptr,&info);
    if(validation!=Status::Success) return validation;
    const auto* bytes=static_cast<const u8*>(table);
    if(!equal(bytes,"DSDT")&&!equal(bytes,"SSDT")) return Status::BadSignature;
    AmlNamespace space{};
    if(!aml_collect_namespace(bytes,info.length,&space)) return Status::Malformed;
    for(u64 offset=36;offset<info.length;++offset) {
        if(bytes[offset]!=0x14) continue;
        const u64 package_start=offset+1;
        u64 package_length=0;u8 encoded=0;
        if(!aml_package_length(bytes+package_start,info.length-package_start,
                               &package_length,&encoded)) continue;
        const u64 package_end=package_start+package_length;
        u64 position=package_start+encoded;
        char method_name[4]{};
        if(!aml_read_name(bytes,package_end,&position,method_name)||position>=package_end) {
            offset=package_end-1;
            continue;
        }
        const u8 flags=bytes[position++];
        bool match=true;
        for(u32 i=0;i<4;++i) if(method_name[i]!=name[i]) match=false;
        if(!match) {
            offset=package_end-1;
            continue;
        }
        if(flags&7U) return Status::Unsupported; // Dynamic arguments are not supported yet.
        AmlPackage result{};
        if(!aml_eval_method_body(bytes,position,package_end,space,io,&result))
            return Status::Malformed;
        *output=result;
        return Status::Success;
    }
    return Status::Unsupported;
}
volatile u32 aml_ec_lock=0;
u8 aml_ec_status() { u8 value=0;asm volatile("inb %1,%0":"=a"(value):"Nd"(static_cast<u16>(0x66)));return value; }
bool aml_ec_wait(u8 mask,bool set) {
    for(u32 attempt=0;attempt<100000;++attempt) {
        const bool value=(aml_ec_status()&mask)!=0;
        if(value==set) return true;
        asm volatile("pause");
    }
    return false;
}
bool aml_ec_read_byte(u8 address,u8* output) {
    if(!output) return false;
    const u64 flags=[](){u64 value=0;asm volatile("pushfq; popq %0; cli":"=r"(value)::"memory");return value;}();
    while(__atomic_exchange_n(&aml_ec_lock,1U,__ATOMIC_ACQUIRE)) asm volatile("pause");
    bool success=aml_ec_wait(0x02,false);
    if(success) {
        asm volatile("outb %0,%1"::"a"(static_cast<u8>(0x80)),"Nd"(static_cast<u16>(0x66)));
        success=aml_ec_wait(0x02,false);
    }
    if(success) {
        asm volatile("outb %0,%1"::"a"(address),"Nd"(static_cast<u16>(0x62)));
        success=aml_ec_wait(0x01,true);
    }
    if(success) asm volatile("inb %1,%0":"=a"(*output):"Nd"(static_cast<u16>(0x62)));
    __atomic_store_n(&aml_ec_lock,0U,__ATOMIC_RELEASE);
    if(flags&(1ULL<<9)) asm volatile("sti":::"memory");
    return success;
}
bool platform_aml_read(void*,u8 address_space,u64 address,u8 bit_offset,u8 bit_width,u64* output) {
    if(!output||!bit_width||bit_width>64||bit_offset>7) return false;
    const u32 byte_count=(static_cast<u32>(bit_offset)+bit_width+7U)/8U;
    if(!byte_count||byte_count>8) return false;
    u64 raw=0;
    if(address_space==1) {
        if(address>0xFFFFU||byte_count>0x10000U-address||byte_count>4) return false;
        if(byte_count==1) { u8 value=0;asm volatile("inb %1,%0":"=a"(value):"Nd"(static_cast<u16>(address)));raw=value; }
        else if(byte_count<=2) { u16 value=0;asm volatile("inw %1,%0":"=a"(value):"Nd"(static_cast<u16>(address)));raw=value; }
        else { u32 value=0;asm volatile("inl %1,%0":"=a"(value):"Nd"(static_cast<u16>(address)));raw=value; }
    } else if(address_space==0) {
        constexpr u64 virtual_base=0xFFFFC00000090000ULL;
        const u64 page=address&~(mm::virtual_memory::kPageSize-1);
        if(page>mm::virtual_memory::kPhysicalAddressMask) return false;
        const u64 offset=address&(mm::virtual_memory::kPageSize-1);
        const bool two=offset+byte_count>mm::virtual_memory::kPageSize;
        if(!mm::virtual_memory::map_kernel_mmio_page(virtual_base,page)) return false;
        if(two&&(page+mm::virtual_memory::kPageSize>mm::virtual_memory::kPhysicalAddressMask||
            !mm::virtual_memory::map_kernel_mmio_page(virtual_base+mm::virtual_memory::kPageSize,
              page+mm::virtual_memory::kPageSize))) {
            (void)mm::virtual_memory::unmap_kernel_mmio_page(virtual_base);return false;
        }
        auto* source=reinterpret_cast<volatile u8*>(virtual_base+offset);
        for(u32 i=0;i<byte_count;++i) raw|=static_cast<u64>(source[i])<<(8U*i);
        (void)mm::virtual_memory::unmap_kernel_mmio_page(virtual_base);
        if(two) (void)mm::virtual_memory::unmap_kernel_mmio_page(virtual_base+mm::virtual_memory::kPageSize);
    } else if(address_space==3) {
        if(address>0xFFU||byte_count>0x100U-address) return false;
        for(u32 i=0;i<byte_count;++i) {
            u8 value=0;if(!aml_ec_read_byte(static_cast<u8>(address+i),&value)) return false;
            raw|=static_cast<u64>(value)<<(8U*i);
        }
    } else return false; // SMBus requires a registered address-space handler.
    raw>>=bit_offset;
    if(bit_width<64) raw&=(1ULL<<bit_width)-1ULL;
    *output=raw;return true;
}
void copy_aml_string(char output[32],const AmlScalar& value) {
    for(u32 i=0;i<32;++i) output[i]=value.type==AmlScalarType::String?value.string[i]:0;
}
}
Status evaluate_aml_method(const void* table,u64 available,const char name[4],AmlPackage* output) {
    return find_aml_value(table,available,name,output);
}
Status evaluate_aml_method_with_io(const void* table,u64 available,const char name[4],
                                   const AmlIo* io,AmlPackage* output) {
    if(!table||!name||!output) return Status::InvalidArgument;
    const Status constant=find_aml_value(table,available,name,output);
    if(constant==Status::Success||constant!=Status::Unsupported) return constant;
    return evaluate_aml_dynamic(table,available,name,io,output);
}
Status initialize_platform_aml_io(AmlIo* output) {
    if(!output) return Status::InvalidArgument;
    *output={platform_aml_read,nullptr};
    return Status::Success;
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
Status read_thermal_zone_temperature_with_io(const void* table,u64 available,const AmlIo* io,
                                             u64* tenths_kelvin) {
    if(!tenths_kelvin) return Status::InvalidArgument;
    AmlPackage value{};
    const Status status=evaluate_aml_method_with_io(table,available,"_TMP",io,&value);
    if(status!=Status::Success) return status;
    if(value.count!=1||value.elements[0].type!=AmlScalarType::Integer||
       value.elements[0].integer<2000||value.elements[0].integer>5000) return Status::Malformed;
    *tenths_kelvin=value.elements[0].integer;return Status::Success;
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
Status read_battery_info_with_io(const void* table,u64 available,const AmlIo* io,BatteryInfo* output) {
    if(!output) return Status::InvalidArgument;
    AmlPackage value{};
    const Status status=evaluate_aml_method_with_io(table,available,"_BIF",io,&value);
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
    for(u32 i=9;i<13;++i) if(value.elements[i].type!=AmlScalarType::String) return Status::Malformed;
    copy_aml_string(output->model_number,value.elements[9]);copy_aml_string(output->serial_number,value.elements[10]);
    copy_aml_string(output->battery_type,value.elements[11]);copy_aml_string(output->oem_info,value.elements[12]);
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
Status read_battery_status_with_io(const void* table,u64 available,const AmlIo* io,BatteryStatus* output) {
    if(!output) return Status::InvalidArgument;
    AmlPackage value{};
    const Status status=evaluate_aml_method_with_io(table,available,"_BST",io,&value);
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
