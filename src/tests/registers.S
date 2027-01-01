.text
.global check_registers
check_registers:
    push %rbp
    push %rbx
    push %r12
    push %r13
    push %r14
    push %r15
    push %rdi
    mov %rdi, %rbp
    lea 1(%rdi), %rbx
    lea 2(%rdi), %r12
    lea 3(%rdi), %r13
    lea 4(%rdi), %r14
    lea 5(%rdi), %r15
    call thread_yield
    pop %rcx
    xor %eax, %eax
    .irp reg, rbp, rbx, r12, r13, r14, r15
        cmp %rcx, %\reg
        jne 1f
        inc %rcx
    .endr
    mov $1, %eax
1:  pop %r15
    pop %r14
    pop %r13
    pop %r12
    pop %rbx
    pop %rbp
    ret
.section .note.GNU-stack,"",@progbits

.text
.global spin_until_stopped
# Keep caller-saved registers live across arbitrary interrupt boundaries.
spin_until_stopped:
    mov %rdi, %r8
    not %r8
    mov %rdi, %r11
    mov %rsi, %rax
1:  cmp %rdi, %r11
    jne 2f
    cmp %rsi, %rax
    jne 2f
    mov %r8, %rcx
    not %rcx
    cmp %rdi, %rcx
    jne 2f
    incq (%rdi)
    cmpb $0, (%rsi)
    je 1b
    mov $1, %eax
    ret
2:  xor %eax, %eax
    ret
