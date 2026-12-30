#include "panic.h"
#include "log.h"
#include "platform.h"

_Noreturn void panic_at(const char *message, const char *location, const char *function)
{
    platform_disable_interrupts();
    log_write(LOG_PANIC, message);
    log_write(LOG_PANIC, location);
    serial_write("[PANIC] Function: ");
    serial_write(function);
    serial_write("\r\n");
    panic_halt();
}

_Noreturn void panic_halt(void)
{
    log_write(LOG_PANIC, "System halted.");
    platform_halt();
}
