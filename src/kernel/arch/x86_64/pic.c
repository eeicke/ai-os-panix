#include "pic.h"
#include "io.h"

#define MASTER 0x20
#define SLAVE  0xa0
#define EOI    0x20
#define READ_ISR 0x0b

static void init_chip(uint16_t command, uint8_t vector, uint8_t cascade)
{
    outb(command, 0x11);       // Cascaded, edge-triggered, ICW4 follows.
    outb(command + 1, vector);
    outb(command + 1, cascade);
    outb(command + 1, 0x01);   // 8086 mode, explicit EOI.
    outb(command + 1, 0xff);
}

void pic_init(void)
{
    init_chip(MASTER, PIC_VECTOR, 1 << PIC_CASCADE);
    init_chip(SLAVE, PIC_VECTOR + 8, PIC_CASCADE);
}

void pic_set_mask(unsigned line, bool masked)
{
    uint16_t port = (line < 8 ? MASTER : SLAVE) + 1;
    uint8_t mask = inb(port);
    uint8_t bit = 1u << (line % 8);
    mask = masked ? mask | bit : mask & ~bit;
    outb(port, mask);
    if (line >= 8)
        pic_set_mask(PIC_CASCADE, mask == 0xff);
}

bool pic_spurious(unsigned line)
{
    if (line != 7 && line != 15)
        return false;
    uint16_t command = line == 7 ? MASTER : SLAVE;
    outb(command, READ_ISR);
    if (inb(command) & 0x80)
        return false;
    // A spurious slave request still put the master's cascade in service.
    if (line == 15)
        outb(MASTER, EOI);
    return true;
}

void pic_eoi(unsigned line)
{
    if (line >= 8)
        outb(SLAVE, EOI);
    outb(MASTER, EOI);
}
