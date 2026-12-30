ENTRY(_start)
SECTIONS
{
    . = 0x2000000;
    .text : { *(.text.entry) *(.text*) }
    .rodata : { *(.rodata*) }
    .data ALIGN(4096) : { *(.data*) }
    .bss ALIGN(4096) : { *(.bss*) *(COMMON) }
}
