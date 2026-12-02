BITS 64
DEFAULT REL

SECTION .text.boot
GLOBAL _start
EXTERN kernel_main
EXTERN __bss_start
EXTERN __bss_end

_start:
    cli
    cld

    ; Preserve the ZBP v1 pointer while clearing the kernel BSS.
    mov r12, rdi

    ; The ZBL supplies a 64 KiB identity-mapped stack.
    test rsp, rsp
    jz .fatal
    and rsp, -16

    lea rdi, [rel __bss_start]
    lea rcx, [rel __bss_end]
    sub rcx, rdi
    xor eax, eax
    rep stosb

    ; Establish a deterministic x87/SSE execution environment.
    mov rax, cr0
    and rax, ~(1 << 2)
    and rax, ~(1 << 3)
    or rax, (1 << 1) | (1 << 5)
    mov cr0, rax

    mov rax, cr4
    or rax, (1 << 9) | (1 << 10)
    btr rax, 18
    mov cr4, rax

    fninit
    ldmxcsr [rel default_mxcsr]

    mov rdi, r12
    and rsp, -16
    call kernel_main

.halt:
    cli
    hlt
    jmp .halt

.fatal:
    mov dx, 0x00E9
    mov al, 'E'
    out dx, al
    jmp .halt

SECTION .rodata
align 4
default_mxcsr: dd 0x1F80
