#include "console.h"
#include "keyboard.h"
#include "bootinfo.h"
#include "log.h"
#include "panic.h"
#include "platform.h"
#include "pmm.h"
#include "vmm.h"
#include "timer.h"
#include "scheduler.h"

static void console_thread(void *arg);

void kernel_main(const struct boot_info *boot)
{
    platform_init();
    console_init(&boot->framebuffer);
    log_debug("Platform initialized");
    if (boot->framebuffer.pixel_format != PIXEL_NONE)
        log_hex(LOG_INFO, "Framebuffer base", boot->framebuffer.base_address);
    if (!pmm_init(boot))
        panic("No usable physical memory");
    log_debug("Physical page allocator initialized");
    if (!vmm_init(boot))
        panic("Virtual memory initialization failed");
    log_debug("Virtual memory initialized");
    log_info("Hello World from Panix");
    scheduler_init();
    timer_init();
    timer_wait_ticks(2);
    log_info("Timer running");
    if (!keyboard_init())
        log_warn("PS/2 keyboard unavailable, using serial input");
    if (!thread_create(process_current(), console_thread, 0))
        panic("Cannot start console thread");
    scheduler_run();
}

static void console_thread(void *arg)
{
    (void)arg;
    log_info("Console ready");
    unsigned column = 0;
    for (;;) {
        char ch = keyboard_read();
        if (!ch)
            ch = serial_read();
        if (!ch) {
            thread_sleep(1);
        } else if (ch == '\r' || ch == '\n') {
            console_write("\r\n");
            column = 0;
        } else if (ch == '\b' || ch == 127) {
            if (column) {
                console_write("\b \b");
                --column;
            }
        } else if (ch >= ' ' && ch <= '~') {
            console_write((char[]){ch, 0});
            ++column;
        }
    }
}
