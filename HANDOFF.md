# Panix session handoff

Read the root README.md for project goals and conventions. The README moved out of plan/.
All requested implementation work through the framebuffer console and smaller font is complete. No next feature has been requested. A shell was suggested only.

## Resume and verify

Run from src/ with GNU EFI, GCC, mtools, QEMU x86_64, OVMF and Python 3 installed.

```sh
make build
make -sj4 test test-keyboard test-irq test-timer test-vmm test-exceptions
make -s run
```

Use `make -s run-gui` instead of `make -s run` to see the framebuffer in a QEMU window. Wait for "Console ready". In terminal mode, quit with Ctrl+A then X.

The full suite passed after the console was added. After resizing the font, the build, host tests and QEMU keyboard test passed. A QEMU screenshot confirmed the smaller text, edited input and cursor. Test targets exit automatically and support Ctrl+C. The exception tests intentionally panic disposable kernels.

## Current design

- src/bootloader/main.c loads the ELF at 32 MiB, captures the active UEFI GOP mode before the final memory map, exits boot services and passes both to the kernel via struct boot_info. See src/kernel/main.c for initialization order. Keep CPU-specific work in src/kernel/arch/x86_64/ behind small interfaces.
- src/kernel/console.c mirrors logs, panic messages and input echo to serial and the framebuffer. RGBX and BGRX are supported. Missing or unsupported modes fall back to serial. The physical framebuffer address relies on inherited identity mappings.
- src/kernel/font.h stores printable ASCII as 5×7 bitmaps. The renderer scales them to 8×12 pixels in 10×16 cells with an underline cursor. src/tests/console.c assumes this cell size when testing wrapping, scrolling, Backspace and scanline padding.
- GDT, IDT, serial logging, panic/KASSERT, and register dumps are active. #DE, #UD, #GP and #PF have specific diagnostics. Exceptions are fatal.
- pmm.h allocates uncleared 4 KiB frames from conventional RAM. vmm.h manages kernel mappings in [VMM_BASE, VMM_END). Data frames remain caller-owned after unmapping. The kernel still relies on inherited identity mappings. plan/higher-half-kernel-migration.md is a future plan.
- Single CPU, dual 8259 PIC, one handler per device IRQ. Register then unmask. Dispatcher handles EOI. PIT IRQ0 runs at approximately 100 Hz. timer_init enables interrupts.
- IRQ1 queues US PS/2 characters for keyboard_read(). QEMU -nographic routes terminal input to COM1, so main.c also polls serial_read(). Both return zero when idle. The console echoes printable ASCII with basic editing. No shell, command execution or line buffer yet. Preserve both input paths for future console work.
