#include "../include/elf_loader.hpp"
#include <cstdio>
#include <cstring>
#include <vector>
static void p16(std::vector<uint8_t>&b,size_t o,uint16_t v){std::memcpy(b.data()+o,&v,2);}
static void p32(std::vector<uint8_t>&b,size_t o,uint32_t v){std::memcpy(b.data()+o,&v,4);}
static void p64(std::vector<uint8_t>&b,size_t o,uint64_t v){std::memcpy(b.data()+o,&v,8);}
static std::vector<uint8_t> image(){std::vector<uint8_t>b(8192);b[0]=127;b[1]='E';b[2]='L';b[3]='F';b[4]=2;b[5]=1;b[6]=1;p16(b,16,2);p16(b,18,62);p32(b,20,1);p64(b,24,0xffffffff80000000ULL);p64(b,32,64);p16(b,52,64);p16(b,54,56);p16(b,56,1);p32(b,64,1);p32(b,68,5);p64(b,72,4096);p64(b,80,0xffffffff80000000ULL);p64(b,96,16);p64(b,104,4096);p64(b,112,4096);return b;}
int main(){zbl::Image o{};zbl::Error e{};auto b=image();if(!zbl::parse(b.data(),b.size(),o,e)||o.count!=1)return 1;b[0]=0;if(zbl::parse(b.data(),b.size(),o,e)||e!=zbl::Error::magic)return 2;b=image();p32(b,68,7);if(zbl::parse(b.data(),b.size(),o,e)||e!=zbl::Error::wx)return 3;b=image();p64(b,104,8);if(zbl::parse(b.data(),b.size(),o,e))return 4;b=image();p64(b,24,0xffffffff90000000ULL);if(zbl::parse(b.data(),b.size(),o,e)||e!=zbl::Error::entry)return 5;std::puts("PASS: ELF parser valid/invalid cases");return 0;}
