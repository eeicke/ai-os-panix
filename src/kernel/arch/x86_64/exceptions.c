#include "pic.h"
#include "log.h"
#include "panic.h"

static void general_protection(uint64_t error)
{
    log_write(LOG_PANIC, "#GP General protection fault");
    if (!error) {
        log_write(LOG_PANIC, "No selector information");
        return;
    }

    // IDT takes precedence over the table indicator bit.
    const char *table = (error & 2) ? "IDT index" : (error & 4) ? "LDT index" : "GDT index";
    log_hex(LOG_PANIC, table, error >> 3);
    if (error & 1)
        log_write(LOG_PANIC, "External event");
}

static void page_fault(uint64_t error)
{
    // Capture CR2 before logging, since another page fault would replace it.
    uint64_t address;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(address));
    log_write(LOG_PANIC, "#PF Page fault");
    log_hex(LOG_PANIC, "Page fault address (CR2)", address);
    log_write(LOG_PANIC, (error & 1) ? "Protection violation" : "Page not present");
    log_write(LOG_PANIC, (error & 4) ? "User mode" : "Supervisor mode");
    if (error & (1u << 4))
        log_write(LOG_PANIC, "Instruction fetch");
    else
        log_write(LOG_PANIC, (error & 2) ? "Write access" : "Read access");
    if (error & (1u << 3))
        log_write(LOG_PANIC, "Reserved page-table bit set");
    if (error & (1u << 5))
        log_write(LOG_PANIC, "Protection key violation");
    if (error & (1u << 6))
        log_write(LOG_PANIC, "Shadow stack access");
}

// Stack layout from interrupt_common, followed by the normalized vector,
// error code and long-mode CPU frame.
struct interrupt_frame {
    uint64_t gpr[15];
    uint64_t vector, error, rip, cs, rflags, rsp, ss;
};

static _Noreturn void fatal_interrupt(const struct interrupt_frame *frame)
{
    static const char *const names[] = {
        "RAX", "RBX", "RCX", "RDX", "RSI", "RDI", "RBP",
        "R8", "R9", "R10", "R11", "R12", "R13", "R14", "R15",
    };
    switch (frame->vector) {
    case 0:
        log_write(LOG_PANIC, "#DE Divide error: zero divisor or quotient overflow");
        break;
    case 6:
        log_write(LOG_PANIC, "#UD Invalid opcode");
        break;
    case 13:
        general_protection(frame->error);
        break;
    case 14:
        page_fault(frame->error);
        break;
    default:
        log_write(LOG_PANIC, frame->vector < 32 ? "Unhandled CPU exception" : "Unhandled interrupt");
        break;
    }
    log_hex(LOG_PANIC, "Vector", frame->vector);
    log_hex(LOG_PANIC, "Error code", frame->error);
    log_hex(LOG_PANIC, "RIP", frame->rip);
    log_hex(LOG_PANIC, "RSP", frame->rsp);
    log_hex(LOG_PANIC, "RFLAGS", frame->rflags);
    log_hex(LOG_PANIC, "CS", frame->cs);
    log_hex(LOG_PANIC, "SS", frame->ss);
    for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        log_hex(LOG_PANIC, names[i], frame->gpr[i]);
    panic_halt();
}

void interrupt_dispatch(const struct interrupt_frame *frame)
{
    if (frame->vector >= PIC_VECTOR && frame->vector < PIC_VECTOR + PIC_LINES) {
        irq_dispatch(frame->vector - PIC_VECTOR);
        return;
    }
    fatal_interrupt(frame);
}
