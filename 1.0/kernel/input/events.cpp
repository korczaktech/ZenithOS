#include <zenith/input/events.hpp>
#include <zenith/kernel/spinlock.hpp>

namespace zenith::input::events {
namespace {
using zenith::kernel::synchronization::LockGuard;
using zenith::kernel::synchronization::Spinlock;
abi::Event queue[abi::kMaximumQueuedEvents]{};
u32 head = 0;
u32 count = 0;
u64 next_sequence = 1;
u64 focused_process = 0;
bool ready = false;
Spinlock lock;
#if !defined(ZENITH_SYNCHRONIZATION_HOST_TEST)
Spinlock ps2_lock;
u32 keyboard_modifiers = 0;
bool keyboard_extended = false;
u8 mouse_packet[3]{};
u8 mouse_packet_size = 0;
u8 mouse_buttons = 0;
u32 mouse_x = 0;
u32 mouse_y = 0;
bool ps2_checked = false;
bool ps2_available = false;

u8 port_read(u16 port) {
    u8 value = 0;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

void port_write(u16 port, u8 value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

bool ps2_wait_input_empty() {
    for (u32 i = 0; i < 100000; ++i) {
        const u8 status = port_read(0x64);
        if (status == 0xFFU) return false;
        if (!(status & 0x02U)) return true;
    }
    return false;
}

bool ps2_wait_output_full(u8* value) {
    if (!value) return false;
    for (u32 i = 0; i < 100000; ++i) {
        const u8 status = port_read(0x64);
        if (status == 0xFFU) return false;
        if (status & 0x01U) {
            *value = port_read(0x60);
            return true;
        }
    }
    return false;
}

bool ps2_initialize_controller() {
    u8 status = port_read(0x64);
    if (status == 0xFFU) return false;
    if (!ps2_wait_input_empty()) return false;
    port_write(0x64, 0xAD); // Disable keyboard port during setup.
    if (!ps2_wait_input_empty()) return false;
    port_write(0x64, 0xA7); // Disable auxiliary port during setup.
    for (u32 i = 0; i < 32; ++i) {
        status = port_read(0x64);
        if (status == 0xFFU || !(status & 0x01U)) break;
        (void)port_read(0x60);
    }
    if (!ps2_wait_input_empty()) return false;
    port_write(0x64, 0x20); // Read controller configuration byte.
    u8 config = 0;
    if (!ps2_wait_output_full(&config)) return false;
    config = static_cast<u8>((config | 0x40U) & ~0x03U); // Set scan-code translation; use polling, not IRQs.
    if (!ps2_wait_input_empty()) return false;
    port_write(0x64, 0x60);
    if (!ps2_wait_input_empty()) return false;
    port_write(0x60, config);
    if (!ps2_wait_input_empty()) return false;
    port_write(0x64, 0xAE);
    if (!ps2_wait_input_empty()) return false;
    port_write(0x64, 0xA8);

    if (!ps2_wait_input_empty()) return false;
    port_write(0x60, 0xF4); // Enable keyboard scanning.
    u8 acknowledgement = 0;
    if (!ps2_wait_output_full(&acknowledgement) || acknowledgement != 0xFAU)
        return false;

    if (!ps2_wait_input_empty()) return false;
    port_write(0x64, 0xD4);
    if (!ps2_wait_input_empty()) return false;
    port_write(0x60, 0xF4); // Enable mouse data reporting.
    // A missing auxiliary device must not disable a working keyboard.
    (void)ps2_wait_output_full(&acknowledgement);
    return true;
}

void publish_keyboard(u8 scan) {
    if (scan == 0xE0) { keyboard_extended = true; return; }
    const bool released = (scan & 0x80U) != 0;
    const u8 code = static_cast<u8>(scan & 0x7FU);
    if (code == 0x2A || code == 0x36) {
        if (released) keyboard_modifiers &= ~1U;
        else keyboard_modifiers |= 1U;
        keyboard_extended = false;
        return;
    }
    if (code == 0x1D) {
        if (released) keyboard_modifiers &= ~2U;
        else keyboard_modifiers |= 2U;
        keyboard_extended = false;
        return;
    }
    if (code == 0x38) {
        if (released) keyboard_modifiers &= ~4U;
        else keyboard_modifiers |= 4U;
        keyboard_extended = false;
        return;
    }
    if (code == 0x3A && !released) keyboard_modifiers ^= 8U;
    if (!released && code && code != 0xFA && code != 0xAA) {
        abi::Event event{sizeof(abi::Event), abi::kEventVersion,
            static_cast<u32>(abi::EventType::KeyDown),
            keyboard_extended ? 1U : 0U, 0, 0, code, keyboard_modifiers, 0, 0};
        (void)publish(event);
    }
    keyboard_extended = false;
}

void publish_mouse_byte(u8 value) {
    if (!mouse_packet_size && !(value & 0x08U)) return;
    mouse_packet[mouse_packet_size++] = value;
    if (mouse_packet_size < 3) return;
    mouse_packet_size = 0;
    const i32 dx = static_cast<i8>(mouse_packet[1]);
    const i32 dy = static_cast<i8>(mouse_packet[2]);
    const i32 next_x = static_cast<i32>(mouse_x) + dx;
    const i32 next_y = static_cast<i32>(mouse_y) - dy;
    mouse_x = next_x < 0 ? 0U : (next_x > 8191 ? 8191U : static_cast<u32>(next_x));
    mouse_y = next_y < 0 ? 0U : (next_y > 8191 ? 8191U : static_cast<u32>(next_y));
    const u8 buttons = static_cast<u8>(mouse_packet[0] & 0x07U);
    if (dx != 0 || dy != 0) {
        abi::Event move{sizeof(abi::Event), abi::kEventVersion,
            static_cast<u32>(abi::EventType::PointerMove),
            buttons, mouse_x, mouse_y, 0, keyboard_modifiers, 0, 0};
        (void)publish(move);
    }
    const bool was_down = (mouse_buttons & 1U) != 0;
    const bool is_down = (buttons & 1U) != 0;
    if (was_down != is_down) {
        abi::Event event{sizeof(abi::Event), abi::kEventVersion,
            static_cast<u32>(is_down ? abi::EventType::PointerDown : abi::EventType::PointerUp),
            buttons, mouse_x, mouse_y, 0, keyboard_modifiers, 0, 0};
        (void)publish(event);
    }
    mouse_buttons = buttons;
}

void poll_ps2() {
    LockGuard guard(ps2_lock);
    if (!ps2_checked) {
        ps2_checked = true;
        ps2_available = ps2_initialize_controller();
    }
    if (!ps2_available) return;
    for (u32 i = 0; i < 16; ++i) {
        const u8 status = port_read(0x64);
        if (status == 0xFFU || !(status & 1U)) break;
        const u8 value = port_read(0x60);
        if (status & 0x20U) publish_mouse_byte(value);
        else publish_keyboard(value);
    }
}
#endif
}

bool initialize() {
    LockGuard guard(lock);
    if (ready) return false;
    head = 0;
    count = 0;
    next_sequence = 1;
    focused_process = 0;
    for (auto& event : queue) event = {};
    ready = true;
    return true;
}

bool is_initialized() { LockGuard guard(lock); return ready; }

Status publish(const abi::Event& event) {
    (void)initialize();
    if (event.size != sizeof(abi::Event) || event.version != abi::kEventVersion ||
        event.type < static_cast<u32>(abi::EventType::PointerDown) ||
        event.type > static_cast<u32>(abi::EventType::PointerMove))
        return Status::InvalidArgument;
    LockGuard guard(lock);
    if (!ready) return Status::NotInitialized;
    if (count == abi::kMaximumQueuedEvents) return Status::QueueFull;
    abi::Event stored = event;
    stored.sequence = next_sequence++;
    queue[(head + count) % abi::kMaximumQueuedEvents] = stored;
    ++count;
    return Status::Success;
}

Status poll(u64 process_id, abi::Event& output) {
    if (!process_id) return Status::InvalidArgument;
    (void)initialize();
#if !defined(ZENITH_SYNCHRONIZATION_HOST_TEST)
    poll_ps2();
#endif
    LockGuard guard(lock);
    if (!focused_process) focused_process = process_id;
    if (focused_process != process_id) return Status::PermissionDenied;
    if (!count) return Status::WouldBlock;
    output = queue[head];
    queue[head] = {};
    head = (head + 1U) % abi::kMaximumQueuedEvents;
    --count;
    return Status::Success;
}

Status set_focus(u64 process_id) {
    if (!process_id) return Status::InvalidArgument;
    (void)initialize();
    LockGuard guard(lock);
    focused_process = process_id;
    return Status::Success;
}

void clear_focus(u64 process_id) {
    if (!process_id) return;
    LockGuard guard(lock);
    if (ready && focused_process == process_id) focused_process = 0;
}
}
