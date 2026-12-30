#include "bootinfo.h"
#include "log.h"
#include "panic.h"
#include "platform.h"
#include "pmm.h"
#include "vmm.h"
#include "timer.h"

void kernel_main(const struct boot_info *boot)
{
    platform_init();
    log_debug("Platform initialized");
    if (!pmm_init(boot))
        panic("No usable physical memory");
    log_debug("Physical page allocator initialized");
    if (!vmm_init())
        panic("Virtual memory initialization failed");
    log_debug("Virtual memory initialized");
    log_info("Hello World from Panix");
    timer_init();
    timer_wait_ticks(2);
    log_info("Timer running");
    for (;;)
        timer_wait_ticks(TIMER_HZ);
}
