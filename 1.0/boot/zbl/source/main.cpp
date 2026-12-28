#include <stdint.h>
#include <stddef.h>
#include "../include/uefi.hpp"
#include "../include/elf_loader.hpp"
#include <zenith/abi/boot_info.hpp>
extern "C" void* memset(void* destination,int value,size_t count){volatile uint8_t* p=static_cast<volatile uint8_t*>(destination);while(count--)*p++=static_cast<uint8_t>(value);return destination;}
namespace {
constexpr EFI_GUID fs_guid{0x964e5b22,0x6459,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
constexpr EFI_GUID info_guid{0x09576e92,0x6d3f,0x11d2,{0x8e,0x39,0,0xa0,0xc9,0x69,0x72,0x3b}};
constexpr EFI_GUID gop_guid{0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
constexpr EFI_GUID acpi_guid{0x8868e871,0xe4f1,0x11d3,{0xbc,0x22,0,0x80,0xc7,0x3c,0x88,0x81}};
struct FileInfo{uint64_t size,file_size,physical_size;uint8_t rest[80];};
EFI_BOOT_SERVICES* bs;EFI_HANDLE handle;uint64_t cr3;
uint64_t pages(uint64_t n){uint64_t a=0xffffffffULL;return n&&bs->alloc_pages(1,2,n,&a)==0?a:0;}
void* pool(uint64_t n){
 if(!n||n>UINT64_MAX-4095)return nullptr;
 const uint64_t count=(n+4095)/4096;
 const uint64_t address=pages(count);
 if(!address)return nullptr;
 auto* bytes=reinterpret_cast<uint8_t*>(address);
 const uint64_t allocated=count*4096;
 for(uint64_t i=0;i<allocated;i++)bytes[i]=0;
 return bytes;
}
bool read_file(uint8_t*&data,uint64_t&size){
 EFI_GUID image_guid{0x5b1b31a1,0x9562,0x11d2,{0x8e,0x3f,0,0xa0,0xc9,0x69,0x72,0x3b}};
 void*raw_image=nullptr;
 if(bs->handle(handle,&image_guid,&raw_image)||!raw_image)return false;
 auto*image=static_cast<EFI_LOADED_IMAGE*>(raw_image);
 if(!image->device)return false;
 void*raw_fs=nullptr;
 EFI_GUID g=fs_guid;
 if(bs->handle(image->device,&g,&raw_fs)||!raw_fs)return false;
 auto*fs=static_cast<EFI_SIMPLE_FS*>(raw_fs);
 EFI_FILE_PROTOCOL*root=nullptr;
 if(fs->open_volume(fs,&root)||!root)return false;
 EFI_FILE_PROTOCOL*f=nullptr;
 if(root->open(root,&f,u"\\zenith.elf",1,0)||!f){root->close(root);return false;}
 EFI_UINTN n=0;
 EFI_GUID ig=info_guid;
 f->getinfo(f,&ig,&n,nullptr);
 if(n<80||n>1024){f->close(f);root->close(root);return false;}
 auto*i=static_cast<FileInfo*>(pool(n));
 if(!i||f->getinfo(f,&ig,&n,i)||i->file_size<64||i->file_size>64*1024*1024){f->close(f);root->close(root);return false;}
 size=i->file_size;
 uint64_t a=pages((size+4095)/4096);
 if(!a){f->close(f);root->close(root);return false;}
 data=reinterpret_cast<uint8_t*>(a);
 EFI_UINTN got=size;
 auto status=f->read(f,&got,data);
 f->close(f);
 root->close(root);
 return status==0&&got==size;
}
struct alignas(4096) Table{uint64_t e[512];};
Table* table(){uint64_t p=pages(1);if(!p)return nullptr;auto*t=reinterpret_cast<Table*>(p);for(int i=0;i<512;i++)t->e[i]=0;return t;}
uint64_t* next(uint64_t*parent,uint32_t i){if(parent[i]&1)return reinterpret_cast<uint64_t*>(parent[i]&0x000ffffffffff000ULL);auto*t=table();if(!t)return nullptr;parent[i]=reinterpret_cast<uint64_t>(t)|3;return t->e;}
bool map(uint64_t va,uint64_t pa,uint64_t flags){auto*r=reinterpret_cast<Table*>(cr3);auto*a=next(r->e,(va>>39)&511);if(!a)return false;auto*b=next(a,(va>>30)&511);if(!b)return false;auto*c=next(b,(va>>21)&511);if(!c)return false;uint32_t i=(va>>12)&511;if(c[i]&1)return false;c[i]=(pa&0x000ffffffffff000ULL)|flags|1;return true;}
bool paging(uint64_t&stack){auto*r=table();if(!r)return false;cr3=reinterpret_cast<uint64_t>(r);auto*a=next(r->e,0);if(!a)return false;
 for(uint32_t n=0;n<4;n++){auto*b=next(a,n);if(!b)return false;for(uint32_t i=0;i<512;i++)b[i]=((uint64_t(n)*512+i)*0x200000ULL)|0x8000000000000083ULL;}
 uint64_t s=pages(16);if(!s)return false;stack=s+65536;return true;}
bool protect_loader_image(){
 EFI_GUID guid{0x5b1b31a1,0x9562,0x11d2,{0x8e,0x3f,0,0xa0,0xc9,0x69,0x72,0x3b}};
 void* raw=nullptr;if(bs->handle(handle,&guid,&raw)||!raw)return false;
 auto* image=static_cast<EFI_LOADED_IMAGE*>(raw);
 uint64_t base=reinterpret_cast<uint64_t>(image->image_base),end;
 if(!image->image_size||zbl::add(base,image->image_size,end)||end>0x100000000ULL)return false;
 uint64_t first=base&zbl::mask,last=(end+4095)&zbl::mask;
 auto* root=reinterpret_cast<Table*>(cr3);auto* pdpt=reinterpret_cast<uint64_t*>(root->e[0]&0x000ffffffffff000ULL);
 for(uint64_t chunk=first&~0x1fffffULL;chunk<last;chunk+=0x200000ULL){
  uint32_t pi=(chunk>>30)&511,di=(chunk>>21)&511;
  auto* pd=reinterpret_cast<uint64_t*>(pdpt[pi]&0x000ffffffffff000ULL);
  auto* pt=table();if(!pt)return false;
  for(uint32_t i=0;i<512;i++)pt->e[i]=(chunk+uint64_t(i)*4096)|0x8000000000000003ULL;
  uint64_t lo=first>chunk?first:chunk,hi=last<chunk+0x200000ULL?last:chunk+0x200000ULL;
  for(uint64_t page=lo;page<hi;page+=4096)pt->e[(page>>12)&511]=page|1ULL;
  pd[di]=reinterpret_cast<uint64_t>(pt)|3ULL;
 }
 return true;
}
bool load(const uint8_t*file,const zbl::Image&im,zenith::abi::KernelSegment*out){
 for(uint32_t i=0;i<im.count;i++){auto&s=im.segments[i];uint64_t base=s.va&zbl::mask,off=s.va-base,n=(off+s.memsz+4095)/4096,phys=pages(n);if(!phys)return false;
 auto*d=reinterpret_cast<uint8_t*>(phys);for(uint64_t j=0;j<n*4096;j++)d[j]=0;for(uint64_t j=0;j<s.filesz;j++)d[off+j]=file[s.off+j];
 uint64_t fl=1|((s.flags&2)?2:0)|((s.flags&1)?0:0x8000000000000000ULL);
 for(uint64_t j=0;j<n;j++)if(!map(base+j*4096,phys+j*4096,fl))return false;
 out[i]={s.va,phys+off,n*4096,s.flags,static_cast<uint32_t>(s.align)};
 }return true;
}
uint32_t memtype(uint32_t t){switch(t){case 7:return 0;case 9:return 3;case 10:return 4;case 11:case 12:return 5;case 8:return 10;case 1:case 2:case 3:case 4:return 2;default:return 1;}}
bool cpu_supported(){
 uint64_t cr4=0;
 __asm__ volatile("mov %%cr4,%0":"=r"(cr4));
 if(cr4&(1ULL<<12))return false;
 uint32_t a=1,b=0,c=0,d=0;
 __asm__ volatile("cpuid":"+a"(a),"=b"(b),"=c"(c),"=d"(d));
 if(!(d&(1U<<26))||!(d&(1U<<9)))return false;
 a=0x80000000U;__asm__ volatile("cpuid":"+a"(a),"=b"(b),"=c"(c),"=d"(d));
 if(a<0x80000001U)return false;
 a=0x80000001U;__asm__ volatile("cpuid":"+a"(a),"=b"(b),"=c"(c),"=d"(d));
 return (d&(1U<<29))&&(d&(1U<<20));
}
void platform(zenith::abi::BootInfo*b,EFI_SYSTEM_TABLE*s){
 uint32_t a=0,c=0,x=0,d=0;__asm__ volatile("cpuid":"+a"(a),"=b"(x),"+c"(c),"=d"(d));*reinterpret_cast<uint32_t*>(b->cpu.vendor)=x;*reinterpret_cast<uint32_t*>(b->cpu.vendor+4)=d;*reinterpret_cast<uint32_t*>(b->cpu.vendor+8)=c;
 a=1;c=0;__asm__ volatile("cpuid":"+a"(a),"=b"(x),"+c"(c),"=d"(d));b->cpu.family=(a>>8)&15;b->cpu.model=(a>>4)&15;b->cpu.stepping=a&15;b->cpu.feature_bits=(uint64_t(d)<<32)|c;
 for(uint64_t i=0;i<s->config_count;i++)if(s->config[i].guid.a==acpi_guid.a&&s->config[i].guid.b==acpi_guid.b)b->rsdp_physical_address=reinterpret_cast<uint64_t>(s->config[i].table);
 void*p=nullptr;EFI_GUID g=gop_guid;if(bs->locate(&g,nullptr,&p)==0&&p){auto*m=static_cast<EFI_GOP*>(p)->mode;if(m&&m->info){b->framebuffer.physical_address=m->fb_base;b->framebuffer.size=m->fb_size;b->framebuffer.width=m->info->width;b->framebuffer.height=m->info->height;b->framebuffer.pixels_per_scanline=m->info->stride;b->framebuffer.pixel_format=m->info->format;}}
}

struct GopBltPixel { uint8_t blue, green, red, reserved; };
using GopBlt = EFI_STATUS(*)(EFI_GOP*, GopBltPixel*, uint32_t,
                             EFI_UINTN, EFI_UINTN, EFI_UINTN, EFI_UINTN,
                             EFI_UINTN, EFI_UINTN, EFI_UINTN);
using UefiStall = EFI_STATUS(*)(EFI_UINTN);

bool splash_fill(EFI_GOP* gop, const GopBltPixel& color,
                 uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
    if (!gop || !gop->blt || !width || !height) return false;
    auto blt = reinterpret_cast<GopBlt>(gop->blt);
    auto pixel = const_cast<GopBltPixel*>(&color);
    return blt(gop, pixel, 0, 0, 0, x, y, width, height, 0) == 0;
}

const uint8_t* splash_glyph(char value) {
    static const uint8_t z[7]={31,1,2,4,8,16,31};
    static const uint8_t e[7]={14,17,31,16,14,0,0};
    static const uint8_t n[7]={17,25,21,19,17,0,0};
    static const uint8_t i[7]={14,4,4,4,14,0,0};
    static const uint8_t t[7]={31,4,4,4,4,0,0};
    static const uint8_t h[7]={17,17,31,17,17,0,0};
    static const uint8_t o[7]={14,17,17,17,14,0,0};
    static const uint8_t s[7]={15,16,14,1,30,0,0};
    switch(value) {
        case 'Z': return z; case 'E': return e; case 'N': return n;
        case 'I': return i; case 'T': return t; case 'H': return h;
        case 'O': return o; case 'S': return s; default: return nullptr;
    }
}

void splash_draw_title(EFI_GOP* gop, uint32_t screen_width,
                       uint32_t screen_height) {
    constexpr char title[]="ZENITHOS";
    const uint32_t scale=screen_width>=1280?10U:(screen_width>=800?7U:5U);
    const uint32_t title_width=(sizeof(title)-1)*6U*scale-scale;
    const uint32_t title_height=7U*scale;
    const uint32_t origin_x=(screen_width-title_width)/2U;
    const uint32_t vertical_offset=title_height/2U+30U*scale;
    const uint32_t origin_y=screen_height/2U>vertical_offset
        ? screen_height/2U-vertical_offset : 12U;
    const GopBltPixel cyan{0xFF,0xD6,0x57,0};
    for(uint32_t letter=0;letter<sizeof(title)-1;++letter) {
        const uint8_t* rows=splash_glyph(title[letter]);
        if(!rows) continue;
        const uint32_t glyph_x=origin_x+letter*6U*scale;
        for(uint32_t row=0;row<7;++row) {
            uint32_t column=0;
            while(column<5) {
                if(!(rows[row]&(1U<<(4U-column)))) { ++column; continue; }
                const uint32_t run_start=column;
                while(column<5 && (rows[row]&(1U<<(4U-column)))) ++column;
                (void)splash_fill(gop,cyan,glyph_x+run_start*scale,
                                  origin_y+row*scale,(column-run_start)*scale,scale);
            }
        }
    }
    const uint32_t bar_width=screen_width<640?screen_width/2U:320U;
    const uint32_t bar_x=(screen_width-bar_width)/2U;
    const uint32_t proposed_y=origin_y+title_height+36U*scale;
    const uint32_t bar_y=proposed_y+8U<screen_height?proposed_y:screen_height-8U;
    const GopBltPixel track{0x42,0x35,0x25,0};
    const GopBltPixel progress{0xFF,0xD6,0x57,0};
    (void)splash_fill(gop,track,bar_x,bar_y,bar_width,8U);
    (void)splash_fill(gop,progress,bar_x,bar_y,bar_width*3U/4U,8U);
}

bool show_startup_splash() {
    void* raw=nullptr;
    EFI_GUID guid=gop_guid;
    if(!bs || bs->locate(&guid,nullptr,&raw)!=0 || !raw) return false;
    auto* gop=static_cast<EFI_GOP*>(raw);
    if(!gop->mode || !gop->mode->info ||
       gop->mode->info->width<320 || gop->mode->info->height<200) return false;
    const uint32_t width=gop->mode->info->width;
    const uint32_t height=gop->mode->info->height;
    const GopBltPixel background{0x20,0x12,0x08,0};
    if(!splash_fill(gop,background,0,0,width,height)) return false;
    splash_draw_title(gop,width,height);
    say("ZENITH_SPLASH_VISIBLE\r\n");
    auto stall=reinterpret_cast<UefiStall>(bs->stall);
    if(stall) (void)stall(1800000);
    return true;
}

bool finish_map(zenith::abi::BootInfo*b,EFI_MEMORY_DESCRIPTOR*m,uint64_t bytes,uint64_t&key,uint64_t&desc){
 for(int attempt=0;attempt<3;attempt++){EFI_UINTN n=bytes;uint32_t ver=0;auto st=bs->get_map(&n,m,&key,&desc,&ver);if(st||!desc||n%desc)return false;uint64_t count=n/desc;if(count>4096)return false;
 auto*out=reinterpret_cast<zenith::abi::MemoryMapEntry*>(b->memory_map_address);
 for(uint64_t i=0;i<count;i++){auto*d=reinterpret_cast<EFI_MEMORY_DESCRIPTOR*>(reinterpret_cast<uint8_t*>(m)+i*desc);out[i]={d->physical,d->pages*4096,static_cast<zenith::abi::MemoryType>(memtype(d->type)),static_cast<uint32_t>(d->attributes),0};}
 b->memory_map_count=count;st=bs->exit_boot(handle,key);if(!st)return true;
 }return false;
}
}
extern "C" [[noreturn]] void zbl_handoff(uint64_t,uint64_t,void*,uint64_t);
extern "C" EFI_STATUS efi_main(EFI_HANDLE h,EFI_SYSTEM_TABLE*s){
 handle=h;bs=services(s);say("ZENITH_ZBL_START\r\n");if(!cpu_supported()){say("ZENITH_ZBL_ERROR_CPU\r\n");stop();}
 uint8_t*file=nullptr;uint64_t size=0;if(!read_file(file,size)){say("ZENITH_ZBL_ERROR_FILE\r\n");stop();}
 zbl::Image im{};zbl::Error err{};if(!zbl::parse(file,size,im,err)){say("ZENITH_ZBL_ERROR_ELF\r\n");stop();}
 auto*b=static_cast<zenith::abi::BootInfo*>(pool(sizeof(zenith::abi::BootInfo)));
 auto*seg=static_cast<zenith::abi::KernelSegment*>(pool(sizeof(zenith::abi::KernelSegment)*im.count));
 auto*mapbuf=static_cast<EFI_MEMORY_DESCRIPTOR*>(pool(1024*1024));
 auto*norm=static_cast<zenith::abi::MemoryMapEntry*>(pool(4096*sizeof(zenith::abi::MemoryMapEntry)));
 if(!b||!seg||!mapbuf||!norm){say("ZENITH_ZBL_ERROR_ALLOC\r\n");stop();}
 for(uint64_t i=0;i<sizeof(*b);i++)reinterpret_cast<uint8_t*>(b)[i]=0;
 b->magic=zenith::abi::kBootInfoMagic;b->version_major=1;b->version_minor=0;b->header_size=sizeof(*b);b->total_size=sizeof(*b);
 b->kernel_segment_count=im.count;b->kernel_segments_address=reinterpret_cast<uint64_t>(seg);b->memory_map_address=reinterpret_cast<uint64_t>(norm);b->memory_map_entry_size=sizeof(*norm);
 uint64_t stack=0;if(!paging(stack)||!protect_loader_image()||!load(file,im,seg)){say("ZENITH_ZBL_ERROR_LOAD\r\n");stop();}
 platform(b,s);(void)show_startup_splash();uint64_t key=0,desc=0;if(!finish_map(b,mapbuf,128*1024,key,desc)){say("ZENITH_ZBL_ERROR_EXIT\r\n");stop();}
 say("ZENITH_ZBL_HANDOFF\r\n");zbl_handoff(cr3,im.entry,b,stack);
}
