#pragma once
#include <zenith/input/abi.hpp>
#include <zenith/types.hpp>

namespace zenith::input::events {
enum class Status : u8 {
    Success, NotInitialized, InvalidArgument, PermissionDenied,
    WouldBlock, QueueFull
};
bool initialize();
bool is_initialized();
Status publish(const abi::Event& event);
Status poll(u64 process_id, abi::Event& output);
Status set_focus(u64 process_id);
void clear_focus(u64 process_id);
}
