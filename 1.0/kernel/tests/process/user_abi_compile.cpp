#include <zenith/user/syscall.hpp>
extern "C" zenith::u64 zenith_user_abi_compile_probe() {
    zenith::u64 value = zenith::user::thread_id();
    value ^= zenith::user::uptime_ticks();
    value ^= zenith::user::yield();
    value ^= zenith::user::abi_version();
    value ^= zenith::user::process_id();
    return value;
}
