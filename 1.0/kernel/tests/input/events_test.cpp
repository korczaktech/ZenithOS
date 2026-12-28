#include <zenith/input/events.hpp>
#include <cstdio>
using namespace zenith;
namespace {
u32 failures = 0;
void check(bool value, const char* name) {
    if (!value) { std::fprintf(stderr, "FAIL: %s\n", name); ++failures; }
}
input::abi::Event event(u32 type, u32 x = 0, u32 y = 0, u32 key = 0) {
    return {sizeof(input::abi::Event), input::abi::kEventVersion, type, 0,
            x, y, key, 0, 123, 0};
}
}
int main() {
    check(input::events::initialize(), "initializes input queue");
    check(input::events::set_focus(7) == input::events::Status::Success,
          "sets focused process");
    check(input::events::publish(event(static_cast<u32>(input::abi::EventType::PointerDown), 12, 34)) ==
          input::events::Status::Success, "publishes pointer event");
    check(input::events::publish(event(static_cast<u32>(input::abi::EventType::PointerMove), 20, 30)) ==
          input::events::Status::Success, "publishes pointer movement");
    check(input::events::publish(event(static_cast<u32>(input::abi::EventType::KeyDown), 0, 0, 13)) ==
          input::events::Status::Success, "publishes keyboard event");
    input::abi::Event received{};
    check(input::events::poll(8, received) == input::events::Status::PermissionDenied,
          "prevents non-focused process from stealing input");
    check(input::events::poll(7, received) == input::events::Status::Success &&
          received.type == static_cast<u32>(input::abi::EventType::PointerDown) &&
          received.x == 12 && received.y == 34 && received.sequence == 1,
          "polls FIFO pointer event");
    check(input::events::poll(7, received) == input::events::Status::Success &&
          received.type == static_cast<u32>(input::abi::EventType::PointerMove) &&
          received.x == 20 && received.y == 30 && received.sequence == 2,
          "polls FIFO pointer movement");
    check(input::events::poll(7, received) == input::events::Status::Success &&
          received.type == static_cast<u32>(input::abi::EventType::KeyDown) &&
          received.key_code == 13 && received.sequence == 3,
          "polls FIFO keyboard event");
    check(input::events::poll(7, received) == input::events::Status::WouldBlock,
          "reports empty queue without blocking");
    auto invalid = event(99);
    check(input::events::publish(invalid) == input::events::Status::InvalidArgument,
          "rejects unknown event type");
    input::events::clear_focus(7);
    check(input::events::poll(7, received) == input::events::Status::WouldBlock,
          "releases focus after application exit");
    if (failures) {
        std::fprintf(stderr, "%u input test(s) failed\n", failures);
        return 1;
    }
    std::puts("PASS: Zenith input event queue tests");
    return 0;
}
