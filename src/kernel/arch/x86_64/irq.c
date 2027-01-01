#include "scheduler.h"
#include "irq.h"
#include <stdint.h>
#include "pic.h"

static irq_handler handlers[PIC_LINES];

static bool valid(unsigned line)
{
    return line < PIC_LINES && line != PIC_CASCADE;
}

// Serialize changes on the boot CPU without enabling interrupts during setup.
uint64_t irq_save(void)
{
    uint64_t flags;
    __asm__ volatile ("pushfq; popq %0; cli" : "=r"(flags) :: "memory");
    return flags;
}

bool irq_enabled(void)
{
    uint64_t flags;
    __asm__ volatile ("pushfq; popq %0" : "=r"(flags) :: "memory");
    return flags & (1u << 9);
}

void irq_enable(void)
{
    __asm__ volatile ("sti" ::: "memory");
}

void irq_wait(void)
{
    // STI delays delivery through HLT so a wakeup cannot be lost.
    __asm__ volatile ("sti; hlt; cli" ::: "memory");
}

static unsigned depth;

bool irq_in_handler(void)
{
    return depth != 0;
}

void irq_restore(uint64_t flags)
{
    if (flags & (1u << 9))
        irq_enable();
}

bool irq_register(unsigned line, irq_handler handler)
{
    if (!valid(line) || !handler)
        return false;
    uint64_t flags = irq_save();
    bool available = !handlers[line];
    if (available)
        handlers[line] = handler;
    irq_restore(flags);
    return available;
}

bool irq_unregister(unsigned line)
{
    if (!valid(line))
        return false;
    uint64_t flags = irq_save();
    bool registered = handlers[line] != 0;
    pic_set_mask(line, true);
    handlers[line] = 0;
    irq_restore(flags);
    return registered;
}

bool irq_mask(unsigned line)
{
    if (!valid(line))
        return false;
    uint64_t flags = irq_save();
    pic_set_mask(line, true);
    irq_restore(flags);
    return true;
}

bool irq_unmask(unsigned line)
{
    if (!valid(line))
        return false;
    uint64_t flags = irq_save();
    bool registered = handlers[line] != 0;
    if (registered)
        pic_set_mask(line, false);
    irq_restore(flags);
    return registered;
}

// Called by the IDT stubs for the remapped PIC vectors only.
void irq_dispatch(unsigned line)
{
    if (pic_spurious(line))
        return;
    ++depth;
    if (handlers[line])
        handlers[line](line);
    else
        pic_set_mask(line, true);
    pic_eoi(line);
    // The interrupt frame stays on this thread's stack until iretq.
    if (--depth == 0)
        scheduler_irq_exit();
}
