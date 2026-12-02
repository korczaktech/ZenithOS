BITS 64
DEFAULT REL
SECTION .text
GLOBAL zbl_handoff
; Microsoft x64: RCX=CR3, RDX=entry, R8=BootInfo, R9=stack.
zbl_handoff:
    cli
    cld
    mov r10, rdx
    mov r11, r8
    mov r12, rcx

    ; Switch to the low, identity-mapped handoff stack before CR3.
    mov rsp, r9
    and rsp, -16

    ; The new page tables contain NX entries: enable EFER.NXE first.
    mov ecx, 0xC0000080
    rdmsr
    bts eax, 11
    wrmsr

    ; Keep four-level paging and supervisor write protection enabled.
    mov rax, cr4
    bts rax, 5
    mov cr4, rax
    mov rax, cr0
    bts rax, 16
    mov cr0, rax

    sub rsp, 16
    mov word [rsp], gdt_end-gdt-1
    lea rax, [rel gdt]
    mov [rsp+2], rax
    lgdt [rsp]
    add rsp, 16

    mov cr3, r12

    push qword 0x08
    lea rax, [rel .reload_cs]
    push rax
    retfq
.reload_cs:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor eax, eax
    mov fs, ax
    mov gs, ax
    mov rsp, r9
    and rsp, -16
    xor rbp, rbp
    mov rdi, r11
    jmp r10

SECTION .rodata
align 8
gdt:
    dq 0
    dq 0x00af9b000000ffff
    dq 0x00cf93000000ffff
gdt_end:
