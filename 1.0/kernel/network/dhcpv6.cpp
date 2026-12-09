#include <zenith/network/dhcpv6.hpp>

namespace zenith::network::dhcpv6 {
namespace {
u16 read16(const u8* p) { return static_cast<u16>((static_cast<u16>(p[0])<<8)|p[1]); }
u32 read24(const u8* p) { return (static_cast<u32>(p[0])<<16)|(static_cast<u32>(p[1])<<8)|p[2]; }
void write16(u8* p,u16 v) { p[0]=static_cast<u8>(v>>8);p[1]=static_cast<u8>(v); }
bool valid_duid(const u8* p,u16 n) {
    if(!p||n<4) return false;
    const u16 type=read16(p);
    if(type==1) return n>=14; // DUID-LLT: type, hardware type, time, link-layer address
    if(type==2) return n>=7;  // DUID-EN: type, enterprise number, identifier
    if(type==3) return n>=6;  // DUID-LL: type, hardware type, link-layer address
    if(type==4) return n==18; // DUID-UUID
    return false;
}
}
Status parse(const void* packet,u32 size,Message* output) {
    if(!packet||!output) return Status::InvalidArgument;
    if(size<4) return Status::Truncated;
    if(size>65539U) return Status::Malformed;
    const auto* p=static_cast<const u8*>(packet);
    output->type=p[0];output->transaction_id=read24(p+1);
    output->options=p+4;output->options_size=static_cast<u16>(size-4);
    if(output->type==0||output->type>13) return Status::Malformed;
    Cursor c{};cursor_init(*output,&c);Option option{};
    for(;;) {
        const Status s=next_option(&c,&option);
        if(s==Status::NotFound) break;
        if(s!=Status::Success) return s;
    }
    return Status::Success;
}
void cursor_init(const Message& message,Cursor* cursor) {
    if(!cursor) return;
    cursor->data=message.options;cursor->size=message.options_size;cursor->offset=0;
}
Status next_option(Cursor* cursor,Option* output) {
    if(!cursor||!output||(!cursor->data&&cursor->size)) return Status::InvalidArgument;
    if(cursor->offset==cursor->size) return Status::NotFound;
    if(cursor->offset>cursor->size||cursor->size-cursor->offset<4) return Status::Truncated;
    const u8* p=cursor->data+cursor->offset;
    const u16 length=read16(p+2);
    if(length>cursor->size-cursor->offset-4) return Status::Truncated;
    output->code=read16(p);output->length=length;output->data=p+4;
    cursor->offset=static_cast<u16>(cursor->offset+4U+length);
    return Status::Success;
}
Status find_option(const Message& message,u16 code,Option* output) {
    if(!output) return Status::InvalidArgument;
    Cursor c{};cursor_init(message,&c);Option item{};
    for(;;) {
        const Status s=next_option(&c,&item);
        if(s!=Status::Success) return s;
        if(item.code==code) {*output=item;return Status::Success;}
    }
}
Status validate_client_id(const Option& option) {
    if(option.code!=1) return Status::InvalidArgument;
    return valid_duid(option.data,option.length)?Status::Success:Status::Malformed;
}
Status validate_server_id(const Option& option) {
    if(option.code!=2) return Status::InvalidArgument;
    return valid_duid(option.data,option.length)?Status::Success:Status::Malformed;
}
Status validate_ia_na(const Option& option) {
    if(option.code!=3) return Status::InvalidArgument;
    if(option.length<12) return Status::Truncated;
    const u32 iaid=(static_cast<u32>(option.data[0])<<24)|
                   (static_cast<u32>(option.data[1])<<16)|
                   (static_cast<u32>(option.data[2])<<8)|option.data[3];
    (void)iaid;
    Cursor c{option.data+12,static_cast<u16>(option.length-12),0};
    Option nested{};
    for(;;) {
        const Status s=next_option(&c,&nested);
        if(s==Status::NotFound) return Status::Success;
        if(s!=Status::Success) return s;
        if(nested.code==5&&nested.length!=24) return Status::Malformed; // IAADDR
        if(nested.code==13&&nested.length!=2) return Status::Malformed; // Status Code
    }
}
Status build_message(u8 type,u32 transaction_id,const Option* options,u16 count,
                     void* output,u32 capacity,u32* written) {
    if(!output||!written||(!options&&count)||type==0||type>13||transaction_id>0xFFFFFFU)
        return Status::InvalidArgument;
    u32 required=4;
    for(u16 i=0;i<count;++i) {
        if(options[i].length&&!options[i].data) return Status::InvalidArgument;
        if(required>0xFFFFFFFFU-4U-options[i].length) return Status::BufferTooSmall;
        required+=4U+options[i].length;
    }
    if(required>capacity) return Status::BufferTooSmall;
    auto* p=static_cast<u8*>(output);p[0]=type;
    p[1]=static_cast<u8>(transaction_id>>16);p[2]=static_cast<u8>(transaction_id>>8);p[3]=static_cast<u8>(transaction_id);
    u32 offset=4;
    for(u16 i=0;i<count;++i) {
        write16(p+offset,options[i].code);write16(p+offset+2,options[i].length);offset+=4;
        for(u16 j=0;j<options[i].length;++j) p[offset+j]=options[i].data[j];
        offset+=options[i].length;
    }
    *written=required;return Status::Success;
}
}