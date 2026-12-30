#include "arch/x86_64/io.h"
#include "bootinfo.h"
#include "irq.h"
#include "log.h"
#include "panic.h"
#include "platform.h"
#include "timer.h"

static volatile unsigned rtc_ticks;

static uint8_t rtc_read(uint8_t reg)
{
    outb(0x70, reg);
    return inb(0x71);
}

static void rtc_write(uint8_t reg, uint8_t value)
{
    outb(0x70, reg);
    outb(0x71, value);
}

static void rtc_handler(unsigned line)
{
    KASSERT(line == 8);
    if (rtc_read(0x0c) & 0x40) // Read status C to clear the periodic request.
        ++rtc_ticks;
}

static void unexpected(unsigned line)
{
    (void)line;
    panic("Unexpected IRQ handler call");
}

void kernel_main(const struct boot_info *boot)
{
    (void)boot;
    platform_init();
    KASSERT(inb(0x21) == 0xff && inb(0xa1) == 0xff);
    KASSERT(!irq_register(2, unexpected));
    KASSERT(!irq_register(16, unexpected));
    KASSERT(!irq_register(1, 0));
    KASSERT(!irq_unmask(8));
    KASSERT(irq_register(7, unexpected));
    KASSERT(irq_register(15, unexpected));
    // Enter the vectors without an in-service bit, simulating spurious IRQs.
    __asm__ volatile ("int $0x27; int $0x2f" ::: "memory");
    KASSERT(irq_unregister(7) && irq_unregister(15));

    KASSERT(irq_register(8, unexpected));
    KASSERT(!irq_register(8, rtc_handler));
    KASSERT(irq_unregister(8) && !irq_unregister(8));
    KASSERT(irq_register(8, rtc_handler));
    uint8_t a = rtc_read(0x0a), b = rtc_read(0x0b);
    rtc_write(0x0a, (a & 0xf0) | 9); // 128 Hz
    rtc_write(0x0b, b | 0x40);
    rtc_read(0x0c);
    KASSERT(irq_unmask(8));
    KASSERT(inb(0x21) == 0xfb && inb(0xa1) == 0xfe);
    timer_init();
    timer_wait_ticks(10);
    KASSERT(rtc_ticks > 1);
    KASSERT(irq_mask(8));
    KASSERT(inb(0x21) == 0xfe && inb(0xa1) == 0xff);
    unsigned before = rtc_ticks;
    timer_wait_ticks(5);
    KASSERT(rtc_ticks == before);
    KASSERT(irq_unmask(8));
    timer_wait_ticks(10);
    KASSERT(rtc_ticks > before + 1);
    KASSERT(irq_unregister(8));
    KASSERT(!irq_unmask(8));
    rtc_write(0x0b, b);
    rtc_write(0x0a, a);
    log_info("IRQ tests passed");
    __asm__ volatile ("outb %0, $0xf4" :: "a"((unsigned char)0x10));
}
