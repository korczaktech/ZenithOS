#include <stdint.h>
using EFI_STATUS = uint64_t;
using EFI_HANDLE = void*;
namespace {
constexpr uint16_t COM1 = 0x03F8;
inline void out8(uint16_t port, uint8_t value) {
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}
inline uint8_t in8(uint16_t port) {
    uint8_t value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}
void serial_init() {
    out8(COM1 + 1, 0x00); out8(COM1 + 3, 0x80);
    out8(COM1 + 0, 0x01); out8(COM1 + 1, 0x00);
    out8(COM1 + 3, 0x03); out8(COM1 + 2, 0xC7);
    out8(COM1 + 4, 0x0B);
}
void serial_write(const char* text) {
    while (*text != '\0') {
        uint32_t attempts = 1000000;
        while ((in8(COM1 + 5) & 0x20) == 0 && attempts != 0) --attempts;
        out8(COM1, static_cast<uint8_t>(*text++));
    }
}
}
extern "C" EFI_STATUS efi_main(EFI_HANDLE, void*) {
    serial_init();
    serial_write("ZENITH_UEFI_APPLICATION_OK\r\n");
    return 0;
}
