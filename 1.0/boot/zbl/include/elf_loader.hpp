#pragma once
#include <stdint.h>
#include <stddef.h>
namespace zbl {
constexpr uint64_t page=4096, mask=~(page-1);
struct Header{uint8_t id[16];uint16_t type,machine;uint32_t version;uint64_t entry,phoff,shoff;uint32_t flags;uint16_t ehsize,phentsize,phnum,shentsize,shnum,shstrndx;};
struct Program{uint32_t type,flags;uint64_t offset,vaddr,paddr,filesz,memsz,align;};
struct Segment{uint64_t va,off,filesz,memsz,align;uint32_t flags;};
struct Image{uint64_t entry;Segment segments[32];uint32_t count;};
enum class Error{ok,truncated,magic,class_,endian,type,machine,header,count,segment,overflow,canonical,overlap,entry,wx,dynamic};
inline bool add(uint64_t a,uint64_t b,uint64_t& r){r=a+b;return r<a;}
inline bool canon(uint64_t a){return (a>>47)==0||(a>>47)==0x1ffffULL;}
inline bool parse(const uint8_t* d,uint64_t n,Image& o,Error& e){
 o={};e=Error::truncated;if(!d||n<64)return false;
 auto*h=reinterpret_cast<const Header*>(d);
 if(h->id[0]!=127||h->id[1]!='E'||h->id[2]!='L'||h->id[3]!='F'){e=Error::magic;return false;}
 if(h->id[4]!=2){e=Error::class_;return false;}if(h->id[5]!=1){e=Error::endian;return false;}
 if(h->type!=2){e=Error::type;return false;}if(h->machine!=62||h->version!=1){e=Error::machine;return false;}
 if(h->ehsize!=64||h->phentsize!=56||!h->phnum){e=Error::header;return false;}
 uint64_t bytes,end;if(h->phnum>128||add(0,uint64_t(h->phnum)*56,bytes)||add(h->phoff,bytes,end)||end>n){e=Error::truncated;return false;}
 bool entry=false;
 for(uint32_t i=0;i<h->phnum;i++){Program p{};auto*s=d+h->phoff+uint64_t(i)*56;for(size_t j=0;j<56;j++)reinterpret_cast<uint8_t*>(&p)[j]=s[j];
  if(p.type==2||p.type==3){e=Error::dynamic;return false;}if(p.type!=1)continue;
  uint64_t fe,me;if(o.count==32){e=Error::count;return false;}
  if(!p.memsz||p.memsz<p.filesz||add(p.offset,p.filesz,fe)||fe>n||add(p.vaddr,p.memsz,me)){e=Error::segment;return false;}
  if(!canon(p.vaddr)||!canon(me-1)||p.vaddr<0xffff800000000000ULL||p.memsz>256ULL*1024*1024||me>UINT64_MAX-4095){e=Error::canonical;return false;}
  if((p.align>1&&((p.align&(p.align-1))||(p.vaddr%p.align)!=(p.offset%p.align)))||((p.vaddr-p.offset)&4095)){e=Error::segment;return false;}
  if((p.flags&3)==3){e=Error::wx;return false;}
  uint64_t lo=p.vaddr&mask,hi=(me+4095)&mask;if(hi<me){e=Error::overflow;return false;}
  for(uint32_t j=0;j<o.count;j++){auto&q=o.segments[j];uint64_t qend=(q.va+q.memsz+4095)&mask;if(lo<qend&&(q.va&mask)<hi){e=Error::overlap;return false;}}
  o.segments[o.count++]={p.vaddr,p.offset,p.filesz,p.memsz,p.align,p.flags};
  if((p.flags&1)&&h->entry>=p.vaddr&&h->entry<me)entry=true;
 }
 if(!o.count){e=Error::segment;return false;}if(!entry){e=Error::entry;return false;}
 o.entry=h->entry;e=Error::ok;return true;
}
}