ENTRY(_start)
PHDRS
{
    code PT_LOAD FLAGS(5);
    constants PT_LOAD FLAGS(4);
    writable PT_LOAD FLAGS(6);
    stack PT_LOAD FLAGS(6);
}
SECTIONS
{
    . = 0xffffffff80000000;
    image_start = .;
    offset = image_start - 0x02000000;
    .text : AT(ADDR(.text) - offset) { *(.text.entry) *(.text*) } :code
    . = ALIGN(4096);
    ro_start = .;
    .rodata : AT(ADDR(.rodata) - offset) { *(.rodata*) } :constants
    . = ALIGN(4096);
    rw_start = .;
    .data : AT(ADDR(.data) - offset) { *(.data*) } :writable
    .bss ALIGN(4096) : AT(ADDR(.bss) - offset) { *(.bss*) *(COMMON) } :writable
    . = ALIGN(4096);
    stack_guard = .;
    . += 4096;
    .stack (NOLOAD) : AT(ADDR(.stack) - offset) { . += 16384; stack_top = .; } :stack
}
