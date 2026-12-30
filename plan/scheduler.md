# Processes, threads and scheduling

Start with cooperative kernel threads on one CPU. Panix already has a periodic
timer, interrupt dispatch and page allocation. A voluntary switch lets us test
stack and register handling before a timer can interrupt arbitrary kernel code.
The first useful workload is the existing console sleeping between input polls.

## 1. Prove a context switch

- Keep policy in shared kernel C. A process owns resources and a list of threads.
  A thread owns its execution context, stack, state and queue links. Schedule
  threads. Start with one permanent kernel process using the current page tables.
- Adopt the boot context as the running thread. Its stack is borrowed. Use a
  bounded table of thread slots and reserve a disjoint range within the VMM
  window for stacks. Start with four writable, non-executable pages per stack
  and an unmapped guard page below. Roll back partial mappings and return
  caller-owned frames on failure. Publish a thread only after setup succeeds.
- Put context creation, switching and interrupt-state operations behind a small
  architecture interface. On x86_64 save the stack pointer and SysV callee-saved
  registers. Build a first stack that enters an ABI-aligned trampoline, enables
  interrupts when safe, calls the entry function with its argument and routes
  return to thread exit. Keep the current general-register-only build.
- Use a FIFO ready queue. Yield appends the running thread if a peer is ready.
  With interrupts disabled, update the queue and current pointer and switch
  stacks. Each resumed caller restores its own previous interrupt state.
  Forbid yielding from device handlers.
- Exit marks the thread dead and switches away permanently. Reclaim its stack
  and slot from a different stack, including when the next thread is new.

**First acceptance test** — Add a disposable QEMU kernel under src/tests and
a time-bounded make test-scheduler target. Have two workers alternate yields,
verify distinct stack locals and preserved registers, return, then reuse their
slots. Check lone-thread yield and allocation failure. Keep normal boot unchanged.

## 2. Sleep, idle and console

- Add a sleeping state and a wake tick. A live thread is running, ready or
  waiting in exactly one place. Protect deadline checks and insertion together
  with interrupts disabled. Use wrap-safe tick comparisons. Zero ticks returns
  immediately. Wake all due sleepers on each tick.
- Initialize scheduler state before timer_init enables interrupts. Keep the
  tick hook optional for standalone timer tests. IRQ0 updates time and wakes
  threads. The IRQ dispatcher retains responsibility for PIC acknowledgement.
- Run idle only when the ready queue is empty. Recheck with interrupts masked,
  then use the architecture's atomic enable-and-wait sequence (sti; hlt on
  x86_64). Recheck after wake and yield to ready work.
- Move the echo loop into a console thread. Sleep one tick when both PS/2 and
  COM1 are empty. Retain timer_wait_ticks for early boot and standalone tests.
  The boot thread can become idle.

**Check** — Test staggered and simultaneous wakes, all workers sleeping,
continued ticks and idle recovery. Run test-keyboard to verify both input paths.

## 3. Preempt kernel threads

- Audit PMM, VMM, console, logging and queue operations for reentry. Protect
  shared mutations against preemption, keep IRQ masking brief and forbid
  blocking while protected. Keep panic output usable.
- Start with a five-tick quantum (about 50 ms). Request rotation on expiry.
  Switch at the outermost IRQ exit after acknowledgement when preemption is
  safe. Honor deferred requests when protection ends.
- Reuse the voluntary switch from the IRQ exit path. Leave the full interrupt
  frame on the outgoing thread's stack. On resumption finish the existing
  register restore and iretq sequence. Keep exception handling separate.

**Check** — Two workers that never yield must both advance while a sleeping
observer wakes on time. Stress register preservation, thread churn, keyboard
input and repeated IRQ delivery. Run the existing host and QEMU suites.

## 4. Give processes independent address spaces

Before user mode, establish kernel-owned page tables and shared kernel mappings.
Coordinate with [the higher-half migration](higher-half-kernel-migration.md)
to remove dependencies on firmware identity mappings, including the framebuffer.

- Add process IDs, address-space ownership and teardown after the last thread
  exits. Switch page tables only when changing address spaces. Keep scheduler
  data and kernel stacks accessible across the switch.
- Test two processes mapping different data at the same virtual address, two
  threads sharing one process's data and reclamation after exit.
- Follow with user permissions, privilege transitions, per-thread kernel stack
  selection on user entry, a minimal syscall interface and user fault handling.
  Prove isolation with a small embedded user program before adding an ELF loader.

Defer SMP, priorities and floating-point context until a workload requires them.
