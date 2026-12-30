#pragma once

void platform_init(void);
void serial_init(void);
void serial_write(const char *text);
void platform_disable_interrupts(void);
_Noreturn void platform_halt(void);
