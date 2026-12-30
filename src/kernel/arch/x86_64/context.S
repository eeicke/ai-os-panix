.text
.global context_create
context_create:
    # The page-aligned top leaves room for a dummy return address.
    # start enters with RSP % 16 == 8, like a normal SysV call.
    lea -64(%rdi), %rax
    movq $0, 56(%rax)
    mov %rsi, 48(%rax)
    xor %ecx, %ecx
1:  movq $0, (%rax,%rcx,8)
    inc %ecx
    cmp $6, %ecx
    jne 1b
    ret

.global context_switch
context_switch:
    push %rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    mov %rsp, (%rdi)
    mov %rsi, %rsp
    pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret
.section .note.GNU-stack,"",@progbits
