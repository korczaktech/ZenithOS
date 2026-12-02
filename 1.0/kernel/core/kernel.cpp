#include <stdint.h>
namespace {
inline void debugcon_write(char value) {
    const uint16_t port = 0x00E9;
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}
void debugcon_write(const char* text) {
    while (*text != '\0') debugcon_write(*text++);
}
}
extern "C" [[noreturn]] void kernel_main(void* boot_info) {
    (void)boot_info;
    debugcon_write("ZENITH_KERNEL_ENTRY_READY\n");
    for (;;) __asm__ volatile("cli; hlt");
}
