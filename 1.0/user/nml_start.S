.section .text._start,"ax"
.global _start
.type _start,@function
_start:
    xor %rbp, %rbp
    xor %rdi, %rdi
    xor %rsi, %rsi
    call main
    mov %rax, %rdi
    mov $4, %rax
    int $0x80
    ud2
