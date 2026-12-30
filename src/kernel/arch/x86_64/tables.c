#include <stdint.h>
#include "platform.h"

struct table_pointer {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

struct interrupt_gate {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t attributes;
    uint16_t offset_middle;
    uint32_t offset_high;
    uint32_t reserved;
};

_Static_assert(sizeof(struct interrupt_gate) == 16, "invalid IDT gate size");

static struct interrupt_gate idt[256] __attribute__((aligned(16)));
extern const uintptr_t interrupt_stubs[256];
extern void pit_interrupt(void);
extern void spurious_irq7(void);
extern void load_tables(const struct table_pointer *idtr);

void platform_init(void)
{
    serial_init();
    for (unsigned i = 0; i < 256; ++i) {
        uintptr_t address = interrupt_stubs[i];
        if (i == 0x20)
            address = (uintptr_t)pit_interrupt;
        if (i == 0x27)
            address = (uintptr_t)spurious_irq7;
        idt[i] = (struct interrupt_gate){
            .offset_low = address,
            .selector = 0x08, // Kernel code segment in interrupts.S
            .attributes = 0x8e, // Present, ring 0, interrupt gate
            .offset_middle = address >> 16,
            .offset_high = address >> 32,
        };
    }
    const struct table_pointer idtr = {sizeof(idt) - 1, (uintptr_t)idt};
    load_tables(&idtr);
}
