#include <zenith/process/elf.hpp>
#include "user_smoke_elf.hpp"
#include <cstdio>
namespace {
bool expect(bool value,const char* message){if(!value)std::fprintf(stderr,"FAIL: %s\n",message);return value;}
}
int main(){
    zenith::u8 image[8192]{};
    const auto size=zenith::process::test::build_smoke_elf(image,sizeof(image));
    zenith::process::elf::Image parsed{};
    zenith::process::elf::Error error{};
    bool ok=true;
    ok &= expect(size==sizeof(image),"fixture generated");
    ok &= expect(zenith::process::elf::parse(image,size,&parsed,&error),"valid ELF64 accepted");
    ok &= expect(parsed.entry==0x0000008000000000ULL && parsed.segment_count==1,"entry and PT_LOAD parsed");
    zenith::u8 bad[8192]{};
    auto reset=[&](){for(zenith::u64 i=0;i<size;++i)bad[i]=image[i];};
    reset();bad[0]=0;ok &= expect(!zenith::process::elf::parse(bad,size,&parsed,&error),"bad magic rejected");
    reset();auto* program=reinterpret_cast<zenith::process::test::Program*>(bad+64);program->flags=7;
    ok &= expect(!zenith::process::elf::parse(bad,size,&parsed,&error) && error==zenith::process::elf::Error::WritableExecutable,"W+X segment rejected");
    reset();program=reinterpret_cast<zenith::process::test::Program*>(bad+64);program->virtual_address=0xFFFFFFFF80000000ULL;
    ok &= expect(!zenith::process::elf::parse(bad,size,&parsed,&error),"kernel address rejected");
    reset();auto* header=reinterpret_cast<zenith::process::test::Header*>(bad);header->entry=0x0000008000001000ULL;
    ok &= expect(!zenith::process::elf::parse(bad,size,&parsed,&error) && error==zenith::process::elf::Error::InvalidEntry,"entry outside executable segment rejected");
    if(!ok)return 1;
    std::puts("PASS: user ELF64 validation");
    return 0;
}
