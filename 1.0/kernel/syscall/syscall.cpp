#include <zenith/syscall/syscall.hpp>
#include <zenith/kernel/scheduler.hpp>
#include <zenith/process/process.hpp>
#include <zenith/network/interface.hpp>
#include <zenith/graphics/framebuffer.hpp>
#include <zenith/input/events.hpp>
namespace zenith::syscall {
namespace {bool ready=false;u64 call_count=0,denied_count=0,invalid_count=0;
i64 socket_error(zenith::network::interface::Status status) {
 using zenith::network::interface::Status;
 switch(status) {
  case Status::Success:return static_cast<i64>(Error::Success);
  case Status::Pending:return static_cast<i64>(Error::WouldBlock);
  case Status::InvalidArgument:return static_cast<i64>(Error::InvalidArgument);
  case Status::Unsupported:return static_cast<i64>(Error::Unsupported);
  case Status::NotInitialized:return static_cast<i64>(Error::NotInitialized);
  default:return static_cast<i64>(Error::OutOfResources);
 }
}
}
extern "C" u64 zenith_interrupt_timer_ticks();
bool initialize(){if(ready)return false;call_count=denied_count=invalid_count=0;ready=true;return true;}
bool is_initialized(){return ready;}
void dispatch(arch::x86_64::InterruptFrame* frame){
 if(!frame)return;
 if(!ready){frame->rax=static_cast<u64>(Error::NotInitialized);return;}
 ++call_count;
 const bool from_user = (frame->cs & 3ULL) == 3ULL;
 if ((frame->cs & 3ULL) != 0 && !from_user) { ++denied_count; frame->rax=static_cast<u64>(Error::PermissionDenied); return; }
 if (from_user && !process::current_process_id()) { ++denied_count; frame->rax=static_cast<u64>(Error::PermissionDenied); return; }
 if(frame->vector!=kInterruptVector){++invalid_count;frame->rax=static_cast<u64>(Error::InvalidState);return;}
 switch(static_cast<Number>(frame->rax)){
 case Number::GetThreadId:{const auto t=kernel::scheduler::current_thread();if(!kernel::scheduler::is_initialized()||!t.valid){frame->rax=static_cast<u64>(Error::InvalidState);return;}frame->rax=t.id;return;}
 case Number::GetUptimeTicks:frame->rax=zenith_interrupt_timer_ticks();return;
 case Number::Yield:if(!kernel::scheduler::is_initialized()){frame->rax=static_cast<u64>(Error::InvalidState);return;}kernel::scheduler::yield();frame->rax=0;return;
 case Number::GetAbiVersion:frame->rax=kAbiVersion;return;
 case Number::GetProcessId:if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}frame->rax=process::current_process_id();return;
 case Number::InputPoll:{
  if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  const u64 owner=process::current_process_id();
  if(!process::validate_user_buffer(owner,frame->rdi,sizeof(zenith::input::abi::Event),true)){
   ++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;
  }
  zenith::input::abi::Event event{};
  const auto status=zenith::input::events::poll(owner,event);
  using InputStatus=zenith::input::events::Status;
  switch(status){
   case InputStatus::Success:
    if(!process::copy_to_user(owner,frame->rdi,&event,sizeof(event))){
     ++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;
    }
    frame->rax=0;return;
   case InputStatus::NotInitialized:frame->rax=static_cast<u64>(Error::NotInitialized);return;
   case InputStatus::WouldBlock:frame->rax=static_cast<u64>(Error::WouldBlock);return;
   case InputStatus::PermissionDenied:++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;
   case InputStatus::InvalidArgument:frame->rax=static_cast<u64>(Error::InvalidArgument);return;
   case InputStatus::QueueFull:frame->rax=static_cast<u64>(Error::OutOfResources);return;
  }
  frame->rax=static_cast<u64>(Error::InvalidState);return;
 }
 case Number::GraphicsGetInfo:{
  if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  const u64 owner=process::current_process_id();
  zenith::graphics::abi::DisplayInfo info{};
  const auto status=zenith::graphics::framebuffer::query(info);
  if(status==zenith::graphics::framebuffer::Status::NotInitialized){frame->rax=static_cast<u64>(Error::NotInitialized);return;}
  if(status!=zenith::graphics::framebuffer::Status::Success){frame->rax=static_cast<u64>(Error::InvalidState);return;}
  if(!process::copy_to_user(owner,frame->rdi,&info,sizeof(info))){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  frame->rax=0;return;
 }
 case Number::GraphicsPresent:{
  if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  zenith::graphics::abi::FrameRequest request{};
  const u64 owner=process::current_process_id();
  if(!process::copy_from_user(owner,frame->rdi,&request,sizeof(request))) {
   ++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;
  }
  const auto status=zenith::graphics::framebuffer::present(owner,request);
  using GraphicsStatus=zenith::graphics::framebuffer::Status;
  switch(status) {
   case GraphicsStatus::Success:frame->rax=0;return;
   case GraphicsStatus::NotInitialized:frame->rax=static_cast<u64>(Error::NotInitialized);return;
   case GraphicsStatus::InvalidArgument:frame->rax=static_cast<u64>(Error::InvalidArgument);return;
   case GraphicsStatus::UnsupportedFormat:frame->rax=static_cast<u64>(Error::Unsupported);return;
   case GraphicsStatus::OutOfRange:frame->rax=static_cast<u64>(Error::InvalidArgument);return;
   case GraphicsStatus::PermissionDenied:
   case GraphicsStatus::CopyFailed:++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;
  }
  frame->rax=static_cast<u64>(Error::InvalidState);return;
 }
 case Number::SocketOpen:{
  if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  if(frame->rdi>1U||frame->rsi>1U){frame->rax=static_cast<u64>(Error::InvalidArgument);return;}
  u32 handle=0;
  const auto status=network::interface::socket_open(process::current_process_id(),
      static_cast<network::interface::SocketFamily>(frame->rdi),
      static_cast<network::interface::SocketType>(frame->rsi),&handle);
  frame->rax=status==network::interface::Status::Success?handle:
      static_cast<u64>(socket_error(status));return;
 }
 case Number::SocketBind:{
  if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  if(frame->rdi>0xFFFFFFFFULL||frame->rsi>0xFFFFU){frame->rax=static_cast<u64>(Error::InvalidArgument);return;}
  frame->rax=static_cast<u64>(socket_error(network::interface::socket_bind(
      process::current_process_id(),static_cast<u32>(frame->rdi),static_cast<u16>(frame->rsi))));return;
 }
 case Number::SocketListen:{
  if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  if(frame->rdi>0xFFFFFFFFULL){frame->rax=static_cast<u64>(Error::InvalidArgument);return;}
  frame->rax=static_cast<u64>(socket_error(network::interface::socket_listen(
      process::current_process_id(),static_cast<u32>(frame->rdi))));return;
 }
 case Number::SocketAccept:{
  if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  if(frame->rdi>0xFFFFFFFFULL){frame->rax=static_cast<u64>(Error::InvalidArgument);return;}
  u32 accepted=0;
  const auto status=network::interface::socket_accept(process::current_process_id(),
      static_cast<u32>(frame->rdi),&accepted);
  frame->rax=status==network::interface::Status::Success?accepted:
      static_cast<u64>(socket_error(status));return;
 }
 case Number::SocketConnect:{
  if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  if(frame->rdi>0xFFFFFFFFULL){frame->rax=static_cast<u64>(Error::InvalidArgument);return;}
  network::interface::SocketAddress peer{};
  if(!process::copy_from_user(process::current_process_id(),frame->rsi,&peer,sizeof(peer))) {
   ++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;
  }
  frame->rax=static_cast<u64>(socket_error(network::interface::socket_connect(
      process::current_process_id(),static_cast<u32>(frame->rdi),&peer)));return;
 }
 case Number::SocketSend:{
  if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  if(frame->rdi>0xFFFFFFFFULL||frame->rdx>5840U){frame->rax=static_cast<u64>(Error::InvalidArgument);return;}
  u8 payload[5840]{};
  if(!process::copy_from_user(process::current_process_id(),frame->rsi,payload,frame->rdx)) {
   ++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;
  }
  frame->rax=static_cast<u64>(socket_error(network::interface::socket_send(
      process::current_process_id(),static_cast<u32>(frame->rdi),payload,static_cast<u16>(frame->rdx))));return;
 }
 case Number::SocketReceive:{
  if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  if(frame->rdi>0xFFFFFFFFULL||frame->rdx>5840U){frame->rax=static_cast<u64>(Error::InvalidArgument);return;}
  const u64 owner=process::current_process_id();
  if((frame->rdx&&!process::validate_user_buffer(owner,frame->rsi,frame->rdx,true))||
     (frame->r10&&!process::validate_user_buffer(owner,frame->r10,sizeof(network::interface::SocketAddress),true))) {
   ++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;
  }
  u8 output[5840]{};u16 received=0;network::interface::SocketAddress peer{};
  const auto status=network::interface::socket_receive(owner,
      static_cast<u32>(frame->rdi),output,static_cast<u16>(frame->rdx),&received,
      frame->r10?&peer:nullptr);
  if(status!=network::interface::Status::Success) {
   frame->rax=static_cast<u64>(socket_error(status));return;
  }
  if(!process::copy_to_user(process::current_process_id(),frame->rsi,output,received)||
     (frame->r10&&!process::copy_to_user(process::current_process_id(),frame->r10,&peer,sizeof(peer)))) {
   frame->rax=static_cast<u64>(Error::PermissionDenied);return;
  }
  frame->rax=received;return;
 }
 case Number::SocketClose:{
  if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  if(frame->rdi>0xFFFFFFFFULL){frame->rax=static_cast<u64>(Error::InvalidArgument);return;}
  frame->rax=static_cast<u64>(socket_error(network::interface::socket_close(
      process::current_process_id(),static_cast<u32>(frame->rdi))));return;
 }
 case Number::SocketShutdownWrite:{
  if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}
  if(frame->rdi>0xFFFFFFFFULL){frame->rax=static_cast<u64>(Error::InvalidArgument);return;}
  frame->rax=static_cast<u64>(socket_error(network::interface::socket_shutdown_write(
      process::current_process_id(),static_cast<u32>(frame->rdi))));return;
 }
 case Number::Exit:if(!from_user){++denied_count;frame->rax=static_cast<u64>(Error::PermissionDenied);return;}process::exit_current(static_cast<i64>(frame->rdi));
 default:++invalid_count;frame->rax=static_cast<u64>(Error::InvalidNumber);return;
 }
}
Statistics statistics(){return {call_count,denied_count,invalid_count};}
}
