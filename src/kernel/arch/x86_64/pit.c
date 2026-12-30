#include "timer.h"
#include "io.h"
#include "irq.h"
#include "panic.h"

#define PIT_COMMAND 0x43
#define PIT_CHANNEL0 0x40
#define PIT_HZ 1193182u

static volatile uint64_t pit_ticks;
static void (*tick_handler)(void);

void timer_set_tick_handler(void (*handler)(void))
{
    tick_handler = handler;
}

static void tick(unsigned line)
{
    (void)line;
    ++pit_ticks;
    if (tick_handler)
        tick_handler();
}

void timer_init(void)
{
    KASSERT(irq_register(0, tick));
    const unsigned divisor = (PIT_HZ + TIMER_HZ / 2) / TIMER_HZ;
    outb(PIT_COMMAND, 0x34); // Channel 0, low/high bytes, periodic rate generator.
    outb(PIT_CHANNEL0, divisor & 0xff);
    outb(PIT_CHANNEL0, divisor >> 8);
    KASSERT(irq_unmask(0));
    __asm__ volatile ("sti" ::: "memory");
}

uint64_t timer_ticks(void)
{
    return pit_ticks;
}

void timer_wait_ticks(uint64_t ticks)
{
    uint64_t start = timer_ticks();
    for (;;) {
        // STI delays delivery until after HLT, closing the check/sleep race.
        __asm__ volatile ("cli" ::: "memory");
        if (timer_ticks() - start >= ticks)
            break;
        __asm__ volatile ("sti; hlt" ::: "memory");
    }
    __asm__ volatile ("sti" ::: "memory");
}
