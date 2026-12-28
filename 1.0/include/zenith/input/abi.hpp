#pragma once
#include <zenith/types.hpp>

namespace zenith::input::abi {
inline constexpr u32 kEventVersion = 1;
inline constexpr u32 kMaximumQueuedEvents = 128;

enum class EventType : u32 {
    PointerDown = 1,
    PointerUp = 2,
    KeyDown = 3,
    Focus = 4,
    Blur = 5,
    TextInput = 6,
    PointerMove = 7
};

struct Event {
    u32 size;
    u32 version;
    u32 type;
    u32 flags;
    u32 x;
    u32 y;
    u32 key_code;
    u32 modifiers;
    u64 timestamp;
    u64 sequence;
};
static_assert(sizeof(Event) == 48);
}
