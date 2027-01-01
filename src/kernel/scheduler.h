#pragma once
#include <stdbool.h>
#include <stdint.h>

// System-wide slots, including the permanent boot thread.
enum { PROCESS_THREAD_LIMIT = 16, THREAD_STACK_PAGES = 4 };

struct process;
typedef void (*thread_entry)(void *);

// Adopt the boot thread once after PMM and VMM initialization.
void scheduler_init(void);
// After timer_init, turn the boot thread into the idle thread permanently.
_Noreturn void scheduler_run(void);
// Spawn a privileged process with one thread. Returns a unique PID or
// zero on failure. Arguments must remain accessible in the child.
uint64_t process_spawn(thread_entry entry, void *arg);
struct process *process_current(void);
uint64_t process_id(const struct process *process);
unsigned process_thread_count(const struct process *process);

// Thread context, current process only. New threads begin with interrupts enabled.
// Returning from entry exits the thread. The boot thread must stay alive.
bool thread_create(struct process *owner, thread_entry entry, void *arg);
void thread_yield(void);
// Worker threads only, with the timer running. Zero returns immediately.
void thread_sleep(uint64_t ticks);
_Noreturn void thread_exit(void);

// Architecture hook after the outermost device IRQ, with interrupts masked.
void scheduler_irq_exit(void);
