# Panix upfront full disclosure.

I can't take credit for the name Panix. The name came from my good friend Tobin Titus way back in the day (an inside joke).

We both spent time sharpening our skills back then by trying to implement various toy operating systems. Always worried that we were falling behind, along with the anxiety that came with it, Tobin came up with the name Panix for the OS we might someday build.

# Panix and AI

This is an experiment to see what kind of OS I can create by letting agents do 100% of the coding and, sometimes, the decision-making. Instead of one-shotting it, I’m going to prompt it piece by piece.

So far the models used:

- GPT-6.3 Astra

# Panix project plan

Panix is a hobby operating system initially targeting 64-bit x86 (x86_64). We will write it in C, using assembly where needed. We will write our own UEFI bootloader and use QEMU to run Panix during initial development.

## Kernel portability

Design the kernel from the start so we can compile the same core for other CPU architectures. Our first target is x86_64. A future port could target 64-bit ARM (AArch64) on a Raspberry Pi.

- Keep CPU-specific operations such as interrupt handling, page table setup, and context switching behind small interfaces that shared kernel code can call.
- Keep platform details such as board initialization and device addresses separate from CPU-specific code. Pass boot information to the kernel in a common format so shared code stays independent of UEFI.
- Let the build select the toolchain, source files, and linker script for the target architecture and platform. Keep x86_64 as the default.

## Project layout

- `./docs/` holds documentation.
- `./plan/` holds project plans.
- `./src/` holds source code and Makefiles.

## Build and run

Run these commands from `src/`.

| Command | Action |
| --- | --- |
| `make build` | Build the OS image. |
| `make run` | Boot in QEMU with a serial terminal. |
| `make run-gui` | Open the QEMU display and mirror console output to the terminal. |
| `make -s test-scheduler` | Verify context switches, stack cleanup, timed sleep, idle wakeups and preemption in QEMU. |
| `make -s test-timer` | Verify repeated PIT interrupts in QEMU and exit automatically. |
| `make -s test-irq` | Test PIC routing, masking and IRQ handlers with the PIT and RTC in QEMU. |
| `make -s test-keyboard` | Verify PS/2 and serial input with the normal kernel image. |

After `make run` prints `Console ready`, type in the terminal to see characters
echoed over COM1. Enter starts a new line and Backspace erases a character.
Press Ctrl+A, then X to quit QEMU. The console echoes text without executing
commands. The PS/2 driver also accepts US-layout keyboard input through IRQ1.

With `make run-gui`, type in the QEMU window or the serial terminal. The
framebuffer console displays printable ASCII, wraps and scrolls automatically,
and shows an underline cursor. It uses the firmware's current RGBX or BGRX
mode. If neither is available, the serial console still works.

## Preemptive scheduling

The kernel process owns the boot thread and up to 15 workers. After startup,
the boot thread becomes idle and halts the CPU whenever the ready queue is
empty. The console runs as a worker and sleeps for one tick when neither input
source has data.

The 100 Hz timer makes sleeping workers ready. After `scheduler_run()`,
workers rotate in FIFO order every five ticks (about 50 ms) when another
worker is ready. Call `thread_yield()` to give up the CPU early.
Use `thread_sleep(ticks)` to wait for timer ticks
while allowing other workers to run. A zero-length sleep returns immediately.

Use `PREEMPT_GUARD()` from `preempt.h` for short sections that share data
between workers on the single CPU. Interrupts continue to run. A pending
switch runs when the outermost guard ends. Never yield, sleep or exit inside
a guard. For data shared with IRQ handlers, use `irq_save()` and
`irq_restore()` around the smallest possible update.
