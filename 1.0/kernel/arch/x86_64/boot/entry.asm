BITS 64
DEFAULT REL
SECTION .text.boot
GLOBAL _start
EXTERN kernel_main
_start:
    mov dx, 0xE9
    mov al, 'K'
    out dx, al
    cli
    cld
    and rsp, -16
    call kernel_main
.halt:
    cli
    hlt
    jmp .halt
