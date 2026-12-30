#include "bootinfo.h"
#include "log.h"
#include "panic.h"
#include "platform.h"
#include "timer.h"

void kernel_main(const struct boot_info *boot)
{
    (void)boot;
    platform_init();
    KASSERT(timer_ticks() == 0);
    timer_init();
    timer_wait_ticks(0);
    for (unsigned i = 0; i < 3; ++i) {
        uint64_t start = timer_ticks();
        timer_wait_ticks(10);
        KASSERT(timer_ticks() - start >= 10);
        log_hex(LOG_INFO, "Timer ticks", timer_ticks());
    }
    log_info("Timer tests passed");
    __asm__ volatile ("outb %0, $0xf4" :: "a"((unsigned char)0x10));
}
