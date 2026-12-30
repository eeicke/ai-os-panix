#include "io.h"
#include "platform.h"

#define COM1 0x3f8

static void write_register(unsigned offset, unsigned char value)
{
    __asm__ volatile ("outb %0, %w1" : : "a"(value), "Nd"(COM1 + offset));
}

void serial_init(void)
{
    write_register(1, 0);    // Disable UART interrupts.
    write_register(3, 0x80); // Enable divisor latch.
    write_register(0, 1);    // 115200 baud.
    write_register(1, 0);
    write_register(3, 3);    // 8 data bits, no parity, one stop bit.
    write_register(2, 7);    // Enable and clear FIFOs.
    write_register(4, 3);    // Assert DTR and RTS.
}

void serial_write(const char *text)
{
    while (*text) {
        unsigned char status;
        do {
            __asm__ volatile ("inb %w1, %0" : "=a"(status) : "Nd"(COM1 + 5));
        } while (!(status & 0x20));
        write_register(0, *text++);
    }
}

char serial_read(void)
{
    return (inb(COM1 + 5) & 1) ? inb(COM1) : 0;
}
