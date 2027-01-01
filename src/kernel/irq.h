#pragma once
#include <stdbool.h>
#include <stdint.h>

// Restore the previous interrupt enable state on this CPU.
uint64_t irq_save(void);
void irq_restore(uint64_t flags);
void irq_enable(void);
// Called with interrupts masked. Atomically enable and wait, then mask again.
void irq_wait(void);
bool irq_enabled(void);
bool irq_in_handler(void);

// One handler per device line. Registration leaves the line masked.
// Handlers run with interrupts disabled. Service the device before returning;
// the dispatcher acknowledges the interrupt controller.
typedef void (*irq_handler)(unsigned line);
bool irq_register(unsigned line, irq_handler handler);
bool irq_unregister(unsigned line); // Masks the line before removing its handler.
bool irq_mask(unsigned line);
bool irq_unmask(unsigned line); // Requires a registered handler.
