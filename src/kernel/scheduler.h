#pragma once
#include <stdbool.h>

// Includes the permanent boot thread.
enum { PROCESS_THREAD_LIMIT = 16, THREAD_STACK_PAGES = 4 };

struct process;
typedef void (*thread_entry)(void *);

// Adopt the boot thread once after PMM and VMM initialization.
void scheduler_init(void);
struct process *process_current(void);
unsigned process_thread_count(const struct process *process);

// Thread context only. New threads begin with interrupts enabled.
// Returning from entry exits the thread. The boot thread must stay alive.
bool thread_create(struct process *owner, thread_entry entry, void *arg);
void thread_yield(void);
_Noreturn void thread_exit(void);
