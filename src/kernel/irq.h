#pragma once
#include <stdbool.h>

// One handler per device line. Registration leaves the line masked.
// Handlers run with interrupts disabled. Service the device before returning;
// the dispatcher acknowledges the interrupt controller.
typedef void (*irq_handler)(unsigned line);
bool irq_register(unsigned line, irq_handler handler);
bool irq_unregister(unsigned line); // Masks the line before removing its handler.
bool irq_mask(unsigned line);
bool irq_unmask(unsigned line); // Requires a registered handler.
