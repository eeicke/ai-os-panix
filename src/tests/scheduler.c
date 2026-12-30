#include "bootinfo.h"
#include "irq.h"
#include "log.h"
#include "panic.h"
#include "platform.h"
#include "pmm.h"
#include "scheduler.h"
#include "timer.h"
#include "vmm.h"

extern int check_registers(uint64_t seed);
static struct process *owner;
static unsigned turns, finished;
static uint64_t stacks[2];

static bool interrupts_enabled(void)
{
    uint64_t flags = irq_save();
    irq_restore(flags);
    return flags & (1u << 9);
}

static void worker(void *arg)
{
    unsigned id = (uintptr_t)arg;
    volatile unsigned local = 100 + id;
    stacks[id] = (uintptr_t)&local;
    unsigned flags;
    KASSERT(vmm_lookup(stacks[id], 0, &flags) && flags == VMM_WRITE);
    KASSERT(process_current() == owner && interrupts_enabled());
    for (unsigned i = 0; i < 100; ++i) {
        KASSERT(turns == 2 * i + id);
        ++turns;
        KASSERT(check_registers(1000 * id + i));
        KASSERT(local == 100 + id && interrupts_enabled());
    }
    ++finished;
    if (id)
        thread_exit();
}

static void immediate(void *arg)
{
    (void)arg;
    ++finished;
}

void kernel_main(const struct boot_info *boot)
{
    platform_init();
    KASSERT(pmm_init(boot) && vmm_init());
    scheduler_init();
    owner = process_current();
    thread_yield();
    KASSERT(!interrupts_enabled() && process_thread_count(owner) == 1);

    // Force a mapping collision halfway through the first stack.
    uint64_t pa = page_alloc();
    uint64_t collision = VMM_END - 2 * PAGE_SIZE;
    KASSERT(pa && vmm_map(collision, pa, VMM_WRITE));
    KASSERT(!thread_create(owner, worker, 0));
    KASSERT(process_thread_count(owner) == 1);
    KASSERT(!vmm_lookup(collision - PAGE_SIZE, 0, 0));
    uint64_t mapped;
    KASSERT(vmm_lookup(collision, &mapped, 0) && mapped == pa);
    KASSERT(vmm_unmap(collision) && page_free(pa));

    timer_init();
    KASSERT(thread_create(owner, worker, 0));
    KASSERT(thread_create(owner, worker, (void *)1));
    KASSERT(process_thread_count(owner) == 3);
    KASSERT(!vmm_lookup(VMM_END - (THREAD_STACK_PAGES + 1) * PAGE_SIZE, 0, 0));
    uint64_t saved = irq_save();
    thread_yield();
    KASSERT(!interrupts_enabled() && turns == 2);
    irq_restore(saved);
    KASSERT(stacks[0] / PAGE_SIZE != stacks[1] / PAGE_SIZE);
    while (process_thread_count(owner) > 1)
        thread_yield();
    KASSERT(finished == 2 && turns == 200);
    for (unsigned i = 0; i < 2; ++i)
        KASSERT(!vmm_lookup(stacks[i], 0, 0));

    for (unsigned round = 0; round < 3; ++round) {
        unsigned count = 0;
        while (thread_create(owner, immediate, 0))
            ++count;
        KASSERT(count == PROCESS_THREAD_LIMIT - 1);
        finished = 0;
        thread_yield();
        KASSERT(finished == count && process_thread_count(owner) == 1);
    }
    KASSERT(interrupts_enabled());
    timer_wait_ticks(2);
    log_info("Scheduler tests passed");
    __asm__ volatile ("outb %0, $0xf4" :: "a"((unsigned char)0x10));
}
