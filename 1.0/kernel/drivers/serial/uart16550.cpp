#include <zenith/drivers/serial.hpp>
namespace zenith::drivers::serial { namespace {
u16 base_port=0;bool initialized=false;
inline void out8(u16 p,u8 v){asm volatile("outb %0,%1"::"a"(v),"Nd"(p));}
inline u8 in8(u16 p){u8 v;asm volatile("inb %1,%0":"=a"(v):"Nd"(p));return v;}
bool probe(Device&d){if(d.bus!=BusType::Platform||!d.resource_count||d.resources[0].type!=ResourceType::IoPort||d.resources[0].length<8||d.resources[0].base>0xFFFF)return false;return initialize(static_cast<u16>(d.resources[0].base));}
void remove(Device&){initialized=false;base_port=0;}
const Driver uart{"uart16550",{BusType::Platform,kAnyId,kAnyId,kAnyClass,kAnyClass,kAnyClass},probe,remove};
}
bool initialize(u16 base){if(!base||base>0xFFF8)return false;base_port=base;out8(base+1,0);out8(base+3,0x80);out8(base,1);out8(base+1,0);out8(base+3,3);out8(base+2,0xC7);out8(base+4,0x0B);initialized=true;return true;}
bool ready(){return initialized;}
bool transmit_ready(){return initialized&&(in8(base_port+5)&0x20U);}
bool receive_ready(){return initialized&&(in8(base_port+5)&0x01U);}
void write(char c){if(!initialized)return;u32 timeout=1000000;while(!transmit_ready()&&--timeout)asm volatile("pause");if(timeout)out8(base_port,static_cast<u8>(c));}
void write(const char*s){if(s)while(*s)write(*s++);}
bool read(char*v){if(!initialized||!v||!(in8(base_port+5)&1U))return false;*v=static_cast<char>(in8(base_port));return true;}
const Driver*driver(){return &uart;}
}
