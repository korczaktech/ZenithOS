#pragma once
#include <zenith/input/abi.hpp>
#include <zenith/user/syscall.hpp>

namespace zenith::user::input {
inline i64 poll(zenith::input::abi::Event& output) {
    const u64 result = invoke(Syscall::InputPoll, reinterpret_cast<u64>(&output));
    return static_cast<i64>(result);
}
}
