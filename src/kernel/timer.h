#pragma once
#include <stdint.h>

#define TIMER_HZ 100u

// Start once after platform initialization. Enables maskable interrupts.
void timer_init(void);
uint64_t timer_ticks(void);
// Idle until at least this many ticks have elapsed. Requires interrupts enabled.
void timer_wait_ticks(uint64_t ticks);
