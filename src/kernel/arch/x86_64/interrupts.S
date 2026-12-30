.section .rodata
.balign 8
gdt:
    .quad 0
    .quad 0x00af9b000000ffff  # 0x08: ring 0, 64-bit code, accessed
    .quad 0x00cf93000000ffff  # 0x10: ring 0, writable data, accessed
gdtr:
    .word gdtr - gdt - 1
    .quad gdt

.text
.global load_tables
load_tables:
    lgdt gdtr(%rip)
    # A far return reloads CS and resumes on the same stack.
    pushq $0x08
    lea 1f(%rip), %rax
    pushq %rax
    lretq
1:  lidt (%rdi)
    mov $0x10, %eax
    mov %ax, %ss
    mov %ax, %ds
    mov %ax, %es
    xor %eax, %eax
    mov %ax, %fs
    mov %ax, %gs
    ret

.section .rodata
.balign 8
.global interrupt_stubs
interrupt_stubs:

.macro stub vector
    .quad .Linterrupt_\vector
    .pushsection .text
.Linterrupt_\vector:
    # Normalize the stack for exceptions without a CPU-pushed error code.
    .if !(\vector == 8 || (\vector >= 10 && \vector <= 14) || \vector == 17 || \vector == 21 || \vector == 29 || \vector == 30)
        pushq $0
    .endif
    pushq $\vector
    jmp interrupt_common
    .popsection
.endm

.altmacro
.set number, 0
.rept 256
    stub %number
    .set number, number + 1
.endr

.text
interrupt_common:
    # Save the interrupted GPRs before using the C ABI. See interrupt_frame.
    cld
    pushq %r15
    pushq %r14
    pushq %r13
    pushq %r12
    pushq %r11
    pushq %r10
    pushq %r9
    pushq %r8
    pushq %rbp
    pushq %rdi
    pushq %rsi
    pushq %rdx
    pushq %rcx
    pushq %rbx
    pushq %rax
    mov %rsp, %rdi
    and $-16, %rsp
    call fatal_interrupt
    ud2
.section .note.GNU-stack,"",@progbits

.text
.global pit_interrupt
pit_interrupt:
    # IRQ0 has no error code. IRETQ restores the interrupted flags.
    pushq %rax
    incq pit_ticks(%rip)
    movb $0x20, %al
    outb %al, $0x20
    popq %rax
    iretq

.global spurious_irq7
spurious_irq7:
    # IRQ7 is masked. A spurious master PIC interrupt needs no EOI.
    iretq
