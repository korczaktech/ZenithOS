#include <zenith/syscall/syscall.hpp>
#include <zenith/kernel/scheduler.hpp>
#include <cstdio>
using namespace zenith;
namespace { u64 fake_ticks=1234; int failures=0;
void check(bool v,const char* m){if(!v){std::fprintf(stderr,"FAIL: %s\n",m);++failures;}}
arch::x86_64::InterruptFrame frame(u64 n){arch::x86_64::InterruptFrame f{};f.vector=syscall::kInterruptVector;f.cs=0x08;f.rax=n;return f;}
}
extern "C" u64 zenith_interrupt_timer_ticks(){return fake_ticks;}
int main(){
 auto pre=frame(3);syscall::dispatch(&pre);check(static_cast<i64>(pre.rax)==-2,"rejects pre-init call");
 check(syscall::initialize(),"initializes");check(!syscall::initialize(),"rejects duplicate init");
 auto user=frame(3);user.cs=0x1B;syscall::dispatch(&user);check(static_cast<i64>(user.rax)==-3,"rejects CPL3");
 auto wrong=frame(3);wrong.vector=0x30;syscall::dispatch(&wrong);check(static_cast<i64>(wrong.rax)==-4,"rejects wrong vector");
 auto unknown=frame(0xFFFF);syscall::dispatch(&unknown);check(static_cast<i64>(unknown.rax)==-1,"rejects unknown syscall");
 auto version=frame(3);syscall::dispatch(&version);check(version.rax==syscall::kAbiVersion,"ABI version");
 auto uptime=frame(1);syscall::dispatch(&uptime);check(uptime.rax==fake_ticks,"uptime ticks");
 auto missing=frame(0);syscall::dispatch(&missing);check(static_cast<i64>(missing.rax)==-4,"thread ID requires scheduler");
 check(kernel::scheduler::initialize(),"scheduler initializes");
 auto tid=frame(0);syscall::dispatch(&tid);check(tid.rax==1,"current thread ID");
 auto yield=frame(2);syscall::dispatch(&yield);check(yield.rax==0,"yield returns success");
 const auto s=syscall::statistics();check(s.calls==8,"counts syscall attempts");check(s.denied==1,"counts denied calls");check(s.invalid==2,"counts invalid calls");
 if(failures){std::fprintf(stderr,"%d syscall test(s) failed\n",failures);return 1;}
 std::puts("PASS: Zenith syscall ABI tests");return 0;
}
