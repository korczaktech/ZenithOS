BITS 16
SECTION .text.ap_trampoline progbits alloc exec nowrite align=16

GLOBAL ap_trampoline_start
GLOBAL ap_trampoline_end
GLOBAL ap_trampoline_gdt_ptr
GLOBAL ap_trampoline_gdt
GLOBAL ap_trampoline_cr3
GLOBAL ap_trampoline_stack
GLOBAL ap_trampoline_entry
GLOBAL ap_trampoline_apic_id
GLOBAL ap_trampoline_mxcsr

ap_trampoline_start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00

    lgdt [abs 0x8000 + (ap_trampoline_gdt_ptr - ap_trampoline_start)]

    mov eax, cr4
    or eax, 0x620
    mov cr4, eax

    mov eax, [abs 0x8000 + (ap_trampoline_cr3 - ap_trampoline_start)]
    mov cr3, eax

    mov ecx, 0xC0000080
    rdmsr
    or eax, 0x100
    mov esi, eax
    mov edi, edx
    mov eax, 0x80000000
    cpuid
    cmp eax, 0x80000001
    jb .write_efer
    mov eax, 0x80000001
    cpuid
    test edx, (1 << 20)
    jz .write_efer
    or esi, 0x800
.write_efer:
    mov eax, esi
    mov edx, edi
    mov ecx, 0xC0000080
    wrmsr

    mov eax, cr0
    and eax, 0xFFFFFFF3
    or eax, 0x80000023
    mov cr0, eax

    jmp dword 0x08:(0x8000 + (ap_trampoline_long_mode - ap_trampoline_start))

BITS 64
ap_trampoline_long_mode:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax

    mov rsp, [rel ap_trampoline_stack]
    and rsp, -16
    fninit
    mov eax, 0x1F80
    mov [rel ap_trampoline_mxcsr], eax
    ldmxcsr [rel ap_trampoline_mxcsr]
    mov edi, [rel ap_trampoline_apic_id]
    mov rax, [rel ap_trampoline_entry]
    call rax

.ap_halt:
    cli
    hlt
    jmp .ap_halt

ALIGN 8
ap_trampoline_gdt_ptr:
    dw 23
    dd 0

ALIGN 8
ap_trampoline_gdt:
    dq 0x0000000000000000
    dq 0x00AF9A000000FFFF
    dq 0x00CF92000000FFFF

ALIGN 8
ap_trampoline_cr3:
    dd 0

ALIGN 8
ap_trampoline_stack:
    dq 0

ap_trampoline_entry:
    dq 0

ap_trampoline_apic_id:
    dd 0

ALIGN 4
ap_trampoline_mxcsr:
    dd 0x1F80

ap_trampoline_end:
