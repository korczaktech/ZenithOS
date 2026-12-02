BITS 64
DEFAULT REL
SECTION .text.boot
GLOBAL _start
EXTERN kernel_main
_start:
    cli
    cld
    and rsp, -16
    call kernel_main
.halt:
    cli
    hlt
    jmp .halt
