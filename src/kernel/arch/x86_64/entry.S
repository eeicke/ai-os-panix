.section .bss
.balign 16
.skip 16384
stack_top:

.section .text.entry,"ax"
.global _start
_start:
    cli
    cld
    # Preserve the boot information pointer in %rdi (System V ABI).
    lea stack_top(%rip), %rsp
    xor %ebp, %ebp
    call kernel_main
    jmp platform_halt

.global platform_disable_interrupts
platform_disable_interrupts:
    cli
    ret

.global platform_halt
platform_halt:
    cli
2:  hlt
    jmp 2b
.section .note.GNU-stack,"",@progbits
