#pragma once
#include <stdint.h>

#define TIMER_HZ 100u

// Optional hook installed before timer_init. Runs in IRQ context.
void timer_set_tick_handler(void (*handler)(void));

// Start once after platform initialization. Enables maskable interrupts.
void timer_init(void);
uint64_t timer_ticks(void);
// Idle until at least this many ticks have elapsed. Requires interrupts enabled.
void timer_wait_ticks(uint64_t ticks);
