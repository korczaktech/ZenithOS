#include <stddef.h>
#include <stdio.h>

extern "C" void* memset(void*, int, size_t);
extern "C" void* memcpy(void*, const void*, size_t);
extern "C" void* memmove(void*, const void*, size_t);
extern "C" int memcmp(const void*, const void*, size_t);

namespace {
int fail(const char* message) {
    printf("FAIL: %s\n", message);
    return 1;
}
}

int main() {
    unsigned char source[] = {1, 2, 3, 4, 5, 6};
    unsigned char target[8] = {};

    if (memset(target, 0xA5, sizeof(target)) != target) return fail("memset return");
    for (auto value : target) if (value != 0xA5) return fail("memset bytes");

    if (memcpy(target, source, sizeof(source)) != target) return fail("memcpy return");
    if (memcmp(target, source, sizeof(source)) != 0) return fail("memcpy content");
    if (memcmp(source, target, 0) != 0) return fail("memcmp zero length");

    memmove(target + 1, target, 5);
    const unsigned char right_expected[] = {1, 1, 2, 3, 4, 5};
    if (memcmp(target, right_expected, sizeof(right_expected)) != 0) return fail("memmove right overlap");

    memmove(target, target + 1, 5);
    const unsigned char left_expected[] = {1, 2, 3, 4, 5};
    if (memcmp(target, left_expected, sizeof(left_expected)) != 0) return fail("memmove left overlap");

    if (memcmp(right_expected, source, sizeof(source)) >= 0) return fail("memcmp ordering");
    if (memcmp(source, source, sizeof(source)) != 0) return fail("memcmp equality");

    __builtin_printf("PASS: freestanding memory runtime\n");
    return 0;
}
