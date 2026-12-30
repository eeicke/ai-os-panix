#pragma once
#include <stdbool.h>

#define PIC_VECTOR 0x20
#define PIC_LINES 16
#define PIC_CASCADE 2

// Internal driver operations. Call with interrupts disabled.
void pic_init(void);
void pic_set_mask(unsigned line, bool masked);
bool pic_spurious(unsigned line);
void pic_eoi(unsigned line);
void irq_dispatch(unsigned line);
