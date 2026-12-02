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
 mov cr3,rcx
 mov rax,cr4
 btr rax,12
 bts rax,5
 mov cr4,rax
 mov rax,cr0
 bts rax,16
 mov cr0,rax
 mov ecx,0xC0000080
 rdmsr
 bts eax,11
 wrmsr
 mov rsp,r9
 and rsp,-16
 xor rbp,rbp
 mov rdi,r11
 jmp r10
