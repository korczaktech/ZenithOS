BITS 64
DEFAULT REL
SECTION .text
GLOBAL zbl_handoff
; Microsoft x64: RCX=CR3, RDX=entry, R8=BootInfo, R9=stack.
zbl_handoff:
 cli
 cld
 mov r10,rdx
 mov r11,r8
 mov dx,0xe9
 mov al,'1'
 out dx,al
 mov cr3,rcx
 mov al,'2'
 out dx,al
 sub rsp,16
 mov word [rsp],gdt_end-gdt-1
 lea rax,[rel gdt]
 mov [rsp+2],rax
 lgdt [rsp]
 add rsp,16
 mov al,'3'
 out dx,al
 push qword 0x08
 lea rax,[rel .reload_cs]
 push rax
 retfq
.reload_cs:
 mov dx,0xe9
 mov al,'R'
 out dx,al
 mov ax,0x10
 mov ds,ax
 mov es,ax
 mov ss,ax
 xor eax,eax
 mov fs,ax
 mov gs,ax
 mov al,'S'
 out dx,al
 mov rax,cr4
 btr rax,12
 bts rax,5
 mov cr4,rax
 mov al,'C'
 out dx,al
 mov rax,cr0
 bts rax,16
 mov cr0,rax
 mov al,'W'
 out dx,al
 mov ecx,0xC0000080
 rdmsr
 bts eax,11
 wrmsr
 mov dx,0xe9
 mov al,'E'
 out dx,al
 mov dx,0xe9
 mov al,'4'
 out dx,al
 mov rsp,r9
 and rsp,-16
 xor rbp,rbp
 mov rdi,r11
 mov al,'5'
 out dx,al
 jmp r10
SECTION .rodata
align 8
gdt: dq 0,0x00af9a000000ffff,0x00cf92000000ffff
gdt_end:
