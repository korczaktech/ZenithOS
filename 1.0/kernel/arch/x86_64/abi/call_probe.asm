BITS 64
DEFAULT REL
SECTION .text
GLOBAL zenith_abi_self_test
EXTERN zenith_abi_test_target
zenith_abi_self_test:
 push rbx
 push rbp
 push r12
 push r13
 push r14
 push r15
 sub rsp,8
 mov rbx,0x1122334455667788
 mov rbp,0x2233445566778899
 mov r12,0x33445566778899AA
 mov r13,0x445566778899AABB
 mov r14,0x5566778899AABBCC
 mov r15,0x66778899AABBCCDD
 mov edi,19
 mov esi,23
 mov edx,42
 call zenith_abi_test_target
 cmp rax,84
 jne .failed
 mov r10,0x1122334455667788
 cmp rbx,r10
 jne .failed
 mov r10,0x2233445566778899
 cmp rbp,r10
 jne .failed
 mov r10,0x33445566778899AA
 cmp r12,r10
 jne .failed
 mov r10,0x445566778899AABB
 cmp r13,r10
 jne .failed
 mov r10,0x5566778899AABBCC
 cmp r14,r10
 jne .failed
 mov r10,0x66778899AABBCCDD
 cmp r15,r10
 jne .failed
 xor eax,eax
 jmp .restore
.failed:
 mov eax,1
.restore:
 add rsp,8
 pop r15
 pop r14
 pop r13
 pop r12
 pop rbp
 pop rbx
 ret
SECTION .note.GNU-stack noalloc noexec nowrite progbits
