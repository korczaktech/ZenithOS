#include <zenith/syscall/syscall.hpp>
#include <zenith/kernel/scheduler.hpp>
#include <zenith/network/interface.hpp>
#include <zenith/process/process.hpp>
#include <zenith/graphics/framebuffer.hpp>
#include <zenith/input/events.hpp>
#include <cstdio>
using namespace zenith;
namespace { u64 fake_ticks=1234; int failures=0; bool socket_send_seen=false;u32 socket_receive_calls=0;
u32 graphics_framebuffer[4]{};
void* graphics_resolve(u64 address) {
 return address==0xE0000000ULL?graphics_framebuffer:nullptr;
}
void check(bool v,const char* m){if(!v){std::fprintf(stderr,"FAIL: %s\n",m);++failures;}}
arch::x86_64::InterruptFrame frame(u64 n){arch::x86_64::InterruptFrame f{};f.vector=syscall::kInterruptVector;f.cs=0x08;f.rax=n;return f;}
extern "C" void syscall_test_set_process_id(u64 id);
}
namespace zenith::network::interface {
Status socket_open(u64 owner,SocketFamily family,SocketType type,u32* handle) {
 if(owner!=1||family!=SocketFamily::IPv4||!handle) return Status::InvalidArgument;
 *handle=type==SocketType::Datagram?77:78;return Status::Success;
}
Status socket_bind(u64 owner,u32 handle,u16 port) { return owner==1&&((handle==77&&port==5353)||(handle==78&&port==8080))?Status::Success:Status::InvalidArgument; }
Status socket_listen(u64 owner,u32 handle) { return owner==1&&handle==78?Status::Success:Status::InvalidArgument; }
Status socket_accept(u64 owner,u32 handle,u32* accepted) {
 if(owner!=1||handle!=78||!accepted) return Status::InvalidArgument;
 *accepted=88;return Status::Success;
}
Status socket_connect(u64 owner,u32 handle,const SocketAddress* peer) {
 return owner==1&&handle==77&&peer&&peer->family==SocketFamily::IPv4&&peer->ipv4==0x01020304U&&peer->port==9000?
     Status::Success:Status::InvalidArgument;
}
Status socket_send(u64 owner,u32 handle,const void* payload,u16 size) {
 const auto* bytes=static_cast<const u8*>(payload);
 socket_send_seen=owner==1&&handle==77&&size==2&&bytes&&bytes[0]=='h'&&bytes[1]=='i';
 return socket_send_seen?Status::Success:Status::InvalidArgument;
}
Status socket_receive(u64 owner,u32 handle,void* output,u16 capacity,u16* received,SocketAddress* peer) {
 ++socket_receive_calls;
 if(owner!=1||handle!=77||capacity<2||!output||!received) return Status::InvalidArgument;
 auto* bytes=static_cast<u8*>(output);bytes[0]='o';bytes[1]='k';*received=2;
 if(peer){*peer={};peer->family=SocketFamily::IPv4;peer->ipv4=0x01020304U;peer->port=9000;}
 return Status::Success;
}
Status socket_shutdown_write(u64 owner,u32 handle) { return owner==1&&handle==88?Status::Success:Status::InvalidArgument; }
Status socket_close(u64 owner,u32 handle) { return owner==1&&(handle==77||handle==78||handle==88)?Status::Success:Status::InvalidArgument; }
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
 syscall_test_set_process_id(1);
 auto stream_open=frame(static_cast<u64>(syscall::Number::SocketOpen));stream_open.cs=0x1B;
 stream_open.rdi=0;stream_open.rsi=1;syscall::dispatch(&stream_open);
 check(stream_open.rax==78,"stream socket open returns process-owned handle");
 auto stream_bind=frame(static_cast<u64>(syscall::Number::SocketBind));stream_bind.cs=0x1B;
 stream_bind.rdi=78;stream_bind.rsi=8080;syscall::dispatch(&stream_bind);
 check(static_cast<i64>(stream_bind.rax)==0,"stream socket bind dispatch");
 auto listen=frame(static_cast<u64>(syscall::Number::SocketListen));listen.cs=0x1B;listen.rdi=78;
 syscall::dispatch(&listen);check(static_cast<i64>(listen.rax)==0,"stream socket listen dispatch");
 auto accept=frame(static_cast<u64>(syscall::Number::SocketAccept));accept.cs=0x1B;accept.rdi=78;
 syscall::dispatch(&accept);check(accept.rax==88,"stream socket accept returns child handle");
 auto stream_close=frame(static_cast<u64>(syscall::Number::SocketClose));stream_close.cs=0x1B;stream_close.rdi=78;
 syscall::dispatch(&stream_close);check(static_cast<i64>(stream_close.rax)==0,"stream listener close dispatch");
 auto shutdown=frame(static_cast<u64>(syscall::Number::SocketShutdownWrite));shutdown.cs=0x1B;shutdown.rdi=88;
 syscall::dispatch(&shutdown);check(static_cast<i64>(shutdown.rax)==0,"TCP write-half shutdown dispatch");
 auto open=frame(static_cast<u64>(syscall::Number::SocketOpen));open.cs=0x1B;open.rdi=0;open.rsi=0;
 syscall::dispatch(&open);check(open.rax==77,"datagram socket open returns process-owned handle");
 auto bind=frame(static_cast<u64>(syscall::Number::SocketBind));bind.cs=0x1B;bind.rdi=77;bind.rsi=5353;
 syscall::dispatch(&bind);check(static_cast<i64>(bind.rax)==0,"datagram socket bind dispatch");
 network::interface::SocketAddress address{};address.family=network::interface::SocketFamily::IPv4;
 address.port=9000;address.ipv4=0x01020304U;
 check(process::copy_to_user(1,0x1000,&address,sizeof(address)),"test writes socket address to user memory");
 auto connect=frame(static_cast<u64>(syscall::Number::SocketConnect));connect.cs=0x1B;connect.rdi=77;connect.rsi=0x1000;
 syscall::dispatch(&connect);check(static_cast<i64>(connect.rax)==0,"datagram socket connect copies checked peer address");
 const u8 message[2]={'h','i'};check(process::copy_to_user(1,0x2000,message,sizeof(message)),"test writes send payload");
 auto send=frame(static_cast<u64>(syscall::Number::SocketSend));send.cs=0x1B;send.rdi=77;send.rsi=0x2000;send.rdx=2;
 syscall::dispatch(&send);check(static_cast<i64>(send.rax)==0&&socket_send_seen,"socket send copies payload from user");
 auto receive=frame(static_cast<u64>(syscall::Number::SocketReceive));receive.cs=0x1B;receive.rdi=77;
 receive.rsi=0x3000;receive.rdx=16;receive.r10=0x4000;
 syscall::dispatch(&receive);check(receive.rax==2,"socket receive returns byte count");
 u8 received[2]{};network::interface::SocketAddress received_peer{};
 check(process::copy_from_user(1,0x3000,received,sizeof(received))&&received[0]=='o'&&received[1]=='k',
       "socket receive copies payload to user memory");
 check(process::copy_from_user(1,0x4000,&received_peer,sizeof(received_peer))&&
       received_peer.port==9000&&received_peer.ipv4==0x01020304U,
       "socket receive copies peer address to user memory");
 auto close=frame(static_cast<u64>(syscall::Number::SocketClose));close.cs=0x1B;close.rdi=77;
 syscall::dispatch(&close);check(static_cast<i64>(close.rax)==0,"datagram socket close dispatch");
 const u32 receives_before_invalid=socket_receive_calls;
 auto invalid_receive=frame(static_cast<u64>(syscall::Number::SocketReceive));invalid_receive.cs=0x1B;
 invalid_receive.rdi=77;invalid_receive.rsi=0x20000;invalid_receive.rdx=16;
 syscall::dispatch(&invalid_receive);
 check(static_cast<i64>(invalid_receive.rax)==static_cast<i64>(syscall::Error::PermissionDenied)&&
       socket_receive_calls==receives_before_invalid,
       "invalid user receive buffer is rejected before consuming socket data");
 const auto s=syscall::statistics();check(s.calls==21,"counts syscall attempts");check(s.denied==2,"counts denied calls");check(s.invalid==2,"counts invalid calls");
 abi::FramebufferInfo framebuffer_info{};
 framebuffer_info.physical_address=0xE0000000ULL;
 framebuffer_info.size=sizeof(graphics_framebuffer);
 framebuffer_info.width=2;framebuffer_info.height=2;
 framebuffer_info.pixels_per_scanline=2;framebuffer_info.pixel_format=1;
 check(graphics::framebuffer::initialize(framebuffer_info,graphics_resolve),
       "initializes graphics service from boot framebuffer");
 const u64 frame_pixels[4]={0xFF010203ULL,0xFF112233ULL,0xFF445566ULL,0xFF778899ULL};
 check(process::copy_to_user(1,0x2000,frame_pixels,sizeof(frame_pixels)),
       "writes frame pixels to user memory");
 graphics::abi::FrameRequest frame_request{
  sizeof(graphics::abi::FrameRequest),graphics::abi::kFrameRequestVersion,
  2,2,2,1,0x2000,4
 };
 check(process::copy_to_user(1,0x1000,&frame_request,sizeof(frame_request)),
       "writes frame request to user memory");
 auto present=frame(static_cast<u64>(syscall::Number::GraphicsPresent));
 present.cs=0x1B;present.rdi=0x1000;syscall::dispatch(&present);
 check(static_cast<i64>(present.rax)==0,"user graphics syscall presents a validated frame");
 for(u32 i=0;i<4;++i)
  check(graphics_framebuffer[i]==static_cast<u32>(frame_pixels[i]),"graphics syscall copies frame to framebuffer");
 auto invoke_present=[&](const graphics::abi::FrameRequest& request)->i64 {
  if(!process::copy_to_user(1,0x1000,&request,sizeof(request))) return -999;
  auto call=frame(static_cast<u64>(syscall::Number::GraphicsPresent));
  call.cs=0x1B;call.rdi=0x1000;syscall::dispatch(&call);
  return static_cast<i64>(call.rax);
 };
 auto invalid_size_request=frame_request;invalid_size_request.size=0;
 check(invoke_present(invalid_size_request)==static_cast<i64>(syscall::Error::InvalidArgument),
       "GraphicsPresent rejects an invalid FrameRequest size");
 auto invalid_version_request=frame_request;invalid_version_request.version=2;
 check(invoke_present(invalid_version_request)==static_cast<i64>(syscall::Error::InvalidArgument),
       "GraphicsPresent rejects an unsupported FrameRequest version");
 auto invalid_dimensions_request=frame_request;invalid_dimensions_request.width=1;
 check(invoke_present(invalid_dimensions_request)==static_cast<i64>(syscall::Error::InvalidArgument),
       "GraphicsPresent rejects dimensions that differ from GOP");
 auto invalid_stride_request=frame_request;invalid_stride_request.stride=1;
 check(invoke_present(invalid_stride_request)==static_cast<i64>(syscall::Error::InvalidArgument),
       "GraphicsPresent rejects a stride that differs from GOP");
 auto invalid_format_request=frame_request;invalid_format_request.pixel_format=0;
 check(invoke_present(invalid_format_request)==static_cast<i64>(syscall::Error::InvalidArgument),
       "GraphicsPresent rejects a pixel format that differs from GOP");
 auto invalid_count_request=frame_request;invalid_count_request.pixel_count=3;
 check(invoke_present(invalid_count_request)==static_cast<i64>(syscall::Error::InvalidArgument),
       "GraphicsPresent rejects an inconsistent pixel count");
 auto invalid_pixels_request=frame_request;invalid_pixels_request.pixels=0x20000;
 check(invoke_present(invalid_pixels_request)==static_cast<i64>(syscall::Error::PermissionDenied),
       "GraphicsPresent rejects a pixel buffer outside the process address space");
 auto denied_graphics=frame(static_cast<u64>(syscall::Number::GraphicsPresent));
 denied_graphics.rdi=0x1000;syscall::dispatch(&denied_graphics);
 check(static_cast<i64>(denied_graphics.rax)==static_cast<i64>(syscall::Error::PermissionDenied),
       "kernel-origin graphics syscall is denied");
 auto display_info_call=frame(static_cast<u64>(syscall::Number::GraphicsGetInfo));
 display_info_call.cs=0x1B;display_info_call.rdi=0x5000;syscall::dispatch(&display_info_call);
 graphics::abi::DisplayInfo display_info{};
 check(static_cast<i64>(display_info_call.rax)==0 &&
       process::copy_from_user(1,0x5000,&display_info,sizeof(display_info)) &&
       display_info.size==sizeof(display_info) && display_info.version==1 &&
       display_info.width==2 && display_info.height==2 &&
       display_info.stride==2 && display_info.pixel_format==1,
       "GraphicsGetInfo returns validated GOP dimensions and format");
 auto invalid_display_info=frame(static_cast<u64>(syscall::Number::GraphicsGetInfo));
 invalid_display_info.cs=0x1B;invalid_display_info.rdi=0x20000;syscall::dispatch(&invalid_display_info);
 check(static_cast<i64>(invalid_display_info.rax)==static_cast<i64>(syscall::Error::PermissionDenied),
       "GraphicsGetInfo rejects invalid user output buffer");
 check(input::events::initialize(),"initializes kernel input event queue");
 check(input::events::set_focus(1)==input::events::Status::Success,"focuses input on process");
 input::abi::Event key_event{sizeof(input::abi::Event),input::abi::kEventVersion,
     static_cast<u32>(input::abi::EventType::KeyDown),0,0,0,13,0,456,0};
 check(input::events::publish(key_event)==input::events::Status::Success,
       "kernel input source publishes normalized key event");
 auto input_poll=frame(static_cast<u64>(syscall::Number::InputPoll));
 input_poll.cs=0x1B;input_poll.rdi=0x6000;syscall::dispatch(&input_poll);
 input::abi::Event received_input{};
 check(static_cast<i64>(input_poll.rax)==0 &&
       process::copy_from_user(1,0x6000,&received_input,sizeof(received_input)) &&
       received_input.type==static_cast<u32>(input::abi::EventType::KeyDown) &&
       received_input.key_code==13 && received_input.sequence==1,
       "InputPoll copies normalized event to focused process");
 auto empty_input=frame(static_cast<u64>(syscall::Number::InputPoll));
 empty_input.cs=0x1B;empty_input.rdi=0x6000;syscall::dispatch(&empty_input);
 check(static_cast<i64>(empty_input.rax)==static_cast<i64>(syscall::Error::WouldBlock),
       "InputPoll returns WouldBlock when queue is empty");
 syscall_test_set_process_id(2);
 auto unfocused_input=frame(static_cast<u64>(syscall::Number::InputPoll));
 unfocused_input.cs=0x1B;unfocused_input.rdi=0x6000;syscall::dispatch(&unfocused_input);
 check(static_cast<i64>(unfocused_input.rax)==static_cast<i64>(syscall::Error::PermissionDenied),
       "InputPoll prevents another process from stealing focused input");
 syscall_test_set_process_id(1);
 auto invalid_input=frame(static_cast<u64>(syscall::Number::InputPoll));
 invalid_input.cs=0x1B;invalid_input.rdi=0x20000;syscall::dispatch(&invalid_input);
 check(static_cast<i64>(invalid_input.rax)==static_cast<i64>(syscall::Error::PermissionDenied),
       "InputPoll rejects invalid user output buffers");

 if(failures){std::fprintf(stderr,"%d syscall test(s) failed\n",failures);return 1;}
 std::puts("PASS: Zenith syscall ABI tests");return 0;
}
