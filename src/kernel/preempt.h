#pragma once
#include <stdbool.h>

// Single CPU. Keep device interrupts live, but never yield, sleep or exit
// inside a protected scope. IRQ handlers must not access guarded resources.
#if __STDC_HOSTED__
// Single-threaded host tests have no scheduler.
#define PREEMPT_GUARD() ((void)0)
#else
bool preempt_disable(void);
void preempt_restore(bool *active);

// GCC cleanup covers early returns and nested calls.
#define PREEMPT_GUARD() \
    bool preempt_guard __attribute__((cleanup(preempt_restore))) = preempt_disable()
#endif
