ENTRY(_start)
SECTIONS
{
    . = 0x2000000;
    image_start = .;
    .text : { *(.text.entry) *(.text*) }
    . = ALIGN(4096);
    ro_start = .;
    .rodata : { *(.rodata*) }
    . = ALIGN(4096);
    rw_start = .;
    .data : { *(.data*) }
    .bss ALIGN(4096) : { *(.bss*) *(COMMON) }
    . = ALIGN(4096);
    stack_guard = .;
    .stack (NOLOAD) : { . += 4096 + 16384; stack_top = .; }
}
