#include <zenith/syscall/syscall.hpp>
#include <zenith/kernel/scheduler.hpp>
namespace zenith::syscall {
namespace {bool ready=false;u64 call_count=0,denied_count=0,invalid_count=0;}
extern "C" u64 zenith_interrupt_timer_ticks();
bool initialize(){if(ready)return false;call_count=denied_count=invalid_count=0;ready=true;return true;}
bool is_initialized(){return ready;}
void dispatch(arch::x86_64::InterruptFrame* frame){
 if(!frame)return;
 if(!ready){frame->rax=static_cast<u64>(Error::NotInitialized);return;}
 ++call_count;
 // Ring 3 remains blocked until Phase 16 installs TSS and trusted kernel stacks.
 if((frame->cs&3ULL)!=0){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
 if(frame->vector!=kInterruptVector){++invalid_count;frame->rax=static_cast<u64>(Error::InvalidState);return;}
 switch(static_cast<Number>(frame->rax)){
 case Number::GetThreadId:{const auto t=kernel::scheduler::current_thread();if(!kernel::scheduler::is_initialized()||!t.valid){frame->rax=static_cast<u64>(Error::InvalidState);return;}frame->rax=t.id;return;}
 case Number::GetUptimeTicks:frame->rax=zenith_interrupt_timer_ticks();return;
 case Number::Yield:if(!kernel::scheduler::is_initialized()){frame->rax=static_cast<u64>(Error::InvalidState);return;}kernel::scheduler::yield();frame->rax=0;return;
 case Number::GetAbiVersion:frame->rax=kAbiVersion;return;
 default:++invalid_count;frame->rax=static_cast<u64>(Error::InvalidNumber);return;
 }
}
Statistics statistics(){return {call_count,denied_count,invalid_count};}
}
