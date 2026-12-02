BITS 64
DEFAULT REL

SECTION .text
EXTERN zenith_interrupt_dispatch
%macro ISR_NOERR 1
GLOBAL zenith_isr_%1
zenith_isr_%1:
    push qword 0
    push qword %1
    jmp zenith_interrupt_common
%endmacro

%macro ISR_ERR 1
GLOBAL zenith_isr_%1
zenith_isr_%1:
    push qword %1
    jmp zenith_interrupt_common
%endmacro

%assign i 0
%rep 32
%if i = 8 || i = 10 || i = 11 || i = 12 || i = 13 || i = 14 || i = 17 || i = 21 || i = 29 || i = 30
    ISR_ERR i
%else
    ISR_NOERR i
%endif
%assign i i+1
%endrep

%assign i 32
%rep 16
    ISR_NOERR i
%assign i i+1
%endrep
ISR_NOERR 48
%assign i 49
%rep 79
    ISR_NOERR i
%assign i i+1
%endrep
ISR_NOERR 128
%assign i 129
%rep 127
    ISR_NOERR i
%assign i i+1
%endrep

zenith_interrupt_common:
    cld
    push rax
    push rbx
    push rcx
    push rdx
    push rbp
    push rsi
    push rdi
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    mov r12, rsp
    mov rdi, rsp
    and rsp, -16
    call zenith_interrupt_dispatch
    mov rsp, rax
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rdi
    pop rsi
    pop rbp
    pop rdx
    pop rcx
    pop rbx
    pop rax
    add rsp, 16
    push rax
    mov ax, 0x10
    test byte [rsp + 16], 3
    jz .restore_segments
    mov ax, 0x23
.restore_segments:
    mov ds, ax
    mov es, ax
    pop rax
    iretq

SECTION .rodata
align 8
GLOBAL zenith_isr_stub_table
zenith_isr_stub_table:
%assign i 0
%rep 256
    dq zenith_isr_%+i
%assign i i+1
%endrep

SECTION .text
GLOBAL zenith_arch_load_gdt
zenith_arch_load_gdt:
    lgdt [rdi]
    push qword 0x08
    lea rax, [rel .reload_cs]
    push rax
    retfq
.reload_cs:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov ax, 0x28
    ltr ax
    ret
