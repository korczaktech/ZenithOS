#pragma once
#include <zenith/types.hpp>
namespace zenith::abi { enum class Status:u64 { Success=0,InvalidArgument=1,InvalidVersion=2,InvalidSize=3,Unsupported=4,OutOfMemory=5,NotReady=6,PermissionDenied=7,HardwareFailure=8,InternalError=9 }; constexpr bool succeeded(Status s){return s==Status::Success;} }