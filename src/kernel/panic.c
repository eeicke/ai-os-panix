#include "console.h"
#include "panic.h"
#include "log.h"
#include "platform.h"

_Noreturn void panic_at(const char *message, const char *location, const char *function)
{
    platform_disable_interrupts();
    log_write(LOG_PANIC, message);
    log_write(LOG_PANIC, location);
    console_write("[PANIC] Function: ");
    console_write(function);
    console_write("\r\n");
    panic_halt();
}

_Noreturn void panic_halt(void)
{
    log_write(LOG_PANIC, "System halted.");
    platform_halt();
}
