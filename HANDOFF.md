# Panix session handoff

Read README.md for project goals, portability conventions and build instructions.
Read plan/scheduler.md for the roadmap. Milestones 1 (20d6b5f) and 2 (3f81b75) are complete and committed. Milestone 3 is implemented in the working tree. Milestone 4 covers independent address spaces.

## Resume and verify

Run from src/ with GNU EFI, GCC, mtools, QEMU x86_64, OVMF and Python 3 installed.

```sh
make build
make -sj3 test test-scheduler test-keyboard test-irq test-timer test-vmm test-exceptions
make -s run
```

Use `make -s run-gui` instead of `make -s run` to see the framebuffer in a QEMU window. Wait for "Console ready". In terminal mode, quit with Ctrl+A then X.

The build and full suite above passed after milestone 3. Test targets exit automatically and support Ctrl+C. The exception tests intentionally panic disposable kernels. Avoid concurrent make invocations that rebuild the shared boot image during QEMU tests.

## Current design

- src/bootloader/main.c loads the ELF at 32 MiB, captures the active UEFI GOP mode before the final memory map, exits boot services and passes both to the kernel via struct boot_info. See src/kernel/main.c for initialization order. Keep CPU-specific work in src/kernel/arch/x86_64/ behind small interfaces.
- src/kernel/console.c mirrors logs, panic messages and input echo to serial and the framebuffer. RGBX and BGRX are supported. Missing or unsupported modes fall back to serial. The physical framebuffer address relies on inherited identity mappings.
- src/kernel/font.h stores printable ASCII as 5×7 bitmaps. The renderer scales them to 8×12 pixels in 10×16 cells with an underline cursor. src/tests/console.c assumes this cell size when testing wrapping, scrolling, Backspace and scanline padding.
- GDT, IDT, serial logging, panic/KASSERT, and register dumps are active. #DE, #UD, #GP and #PF have specific diagnostics. Exceptions are fatal.
- pmm.h allocates uncleared 4 KiB frames from conventional RAM. vmm.h manages kernel mappings in [VMM_BASE, VMM_END). Data frames remain caller-owned after unmapping. The kernel still relies on inherited identity mappings. plan/higher-half-kernel-migration.md is a future plan.
- Single CPU, dual 8259 PIC, one handler per device IRQ. Register then unmask. Dispatcher handles EOI. PIT IRQ0 runs at approximately 100 Hz. timer_init enables interrupts.
- IRQ1 queues US PS/2 characters for keyboard_read(). QEMU -nographic routes terminal input to COM1, so main.c also polls serial_read(). Both return zero when idle. The console echoes printable ASCII with basic editing. No shell, command execution or line buffer yet. Preserve both input paths for future console work.

## Scheduler as of milestone 3

- src/kernel/scheduler.c and scheduler.h implement one kernel process with 16 slots. Slot zero borrows the boot stack and becomes idle in scheduler_run(). Workers have four writable NX pages above an unmapped guard at the top of the VMM window. Returning or calling thread_exit() retires the worker. The incoming thread reaps it on a different stack.
- The FIFO queue operates cooperatively until scheduler_run(). thread_yield(), thread_sleep() and thread_exit() switch with interrupts masked. arch/x86_64/context.S saves SysV callee-saved registers and the stack pointer. A new worker enters start_thread(), reaps, then enables interrupts. Resumed callers restore their own IRQ state.
- scheduler_init() installs an optional PIT callback before timer_init(). Each tick scans 15 worker slots and enqueues expired sleepers. Idle checks the queue with IRQs masked and uses irq_wait() (sti; hlt; cli). The console worker sleeps one tick when both inputs are empty. timer_wait_ticks() remains for startup and tests.
- src/tests/scheduler.c and registers.S cover switching, stack mapping rollback, cleanup, slot reuse, interrupt state, simultaneous and staggered wakes and idle recovery. Some assertions assume deterministic cooperative order.
- Once scheduler_run() starts, the tick callback requests rotation every five ticks if another worker is ready. After PIC EOI and outermost IRQ exit, scheduler_irq_exit() switches stacks. The interrupted worker resumes through the saved frame and iretq.
- PREEMPT_GUARD() defers rotation across nested thread-only operations in PMM, VMM, console, logging and thread creation. Never block inside a guard. IRQ-shared queue updates still require IRQ masking.
- test-scheduler also checks deferred rotation, caller-saved registers and repeated observer wakeups while two workers spin without yielding.

## Next session — milestone 4

Review plan/scheduler.md and plan/higher-half-kernel-migration.md. Establish kernel-owned page tables and shared kernel mappings before adding independent process address spaces. Account for the framebuffer, boot stack and physical memory accesses that rely on firmware mappings.
