#include "timer.h"

#define PIC_MASTER 0x20
#define PIC_SLAVE  0xa0
#define PIT_COMMAND 0x43
#define PIT_CHANNEL0 0x40
#define PIT_HZ 1193182u

// Updated by pit_interrupt. Aligned 64-bit reads are atomic on x86_64.
volatile uint64_t pit_ticks;

static void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0, %w1" :: "a"(value), "Nd"(port));
}

static void pic_init(uint16_t command, uint8_t vector, uint8_t cascade)
{
    outb(command, 0x11);       // Cascaded, edge-triggered, ICW4 follows.
    outb(command + 1, vector);
    outb(command + 1, cascade);
    outb(command + 1, 0x01);   // 8086 mode, explicit EOI.
    outb(command + 1, 0xff);   // Mask every line during setup.
}

void timer_init(void)
{
    // Move IRQs away from CPU exceptions. The slave is on master IRQ2.
    pic_init(PIC_MASTER, 0x20, 1 << 2);
    pic_init(PIC_SLAVE, 0x28, 2);

    const unsigned divisor = (PIT_HZ + TIMER_HZ / 2) / TIMER_HZ;
    outb(PIT_COMMAND, 0x34); // Channel 0, low/high bytes, periodic rate generator.
    outb(PIT_CHANNEL0, divisor & 0xff);
    outb(PIT_CHANNEL0, divisor >> 8);
    outb(PIC_MASTER + 1, 0xfe); // IRQ0 only.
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
