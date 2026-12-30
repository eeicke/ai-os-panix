#include "panic.h"
#include <stdint.h>
#include "log.h"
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
extern void load_tables(const struct table_pointer *idtr);

void platform_init(void)
{
    serial_init();
    for (unsigned i = 0; i < 256; ++i) {
        uintptr_t address = interrupt_stubs[i];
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

// Stack layout from interrupt_common, followed by the normalized vector,
// error code and long-mode CPU frame.
struct interrupt_frame {
    uint64_t gpr[15];
    uint64_t vector, error, rip, cs, rflags, rsp, ss;
};

_Noreturn void fatal_interrupt(const struct interrupt_frame *frame)
{
    static const char *const names[] = {
        "RAX", "RBX", "RCX", "RDX", "RSI", "RDI", "RBP",
        "R8", "R9", "R10", "R11", "R12", "R13", "R14", "R15",
    };
    // Interrupt gates have already disabled maskable interrupts.
    uint64_t cr2;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
    log_hex(LOG_PANIC, "Unhandled interrupt", frame->vector);
    log_hex(LOG_PANIC, "Error code", frame->error);
    if (frame->vector == 14)
        log_hex(LOG_PANIC, "Page fault address (CR2)", cr2);
    log_hex(LOG_PANIC, "RIP", frame->rip);
    log_hex(LOG_PANIC, "RSP", frame->rsp);
    log_hex(LOG_PANIC, "RFLAGS", frame->rflags);
    log_hex(LOG_PANIC, "CS", frame->cs);
    log_hex(LOG_PANIC, "SS", frame->ss);
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        log_hex(LOG_PANIC, names[i], frame->gpr[i]);
    panic_halt();
}
