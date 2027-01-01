#include "preempt.h"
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

static volatile uint64_t progress[2];
static volatile bool stop;
extern int spin_until_stopped(volatile uint64_t *counter, volatile bool *done);

static void spinner(void *arg)
{
    KASSERT(spin_until_stopped(&progress[(uintptr_t)arg], &stop));
    KASSERT(interrupts_enabled() && !irq_in_handler());
}

static void test_preemption(void)
{
    {
        PREEMPT_GUARD();
        for (uintptr_t i = 0; i < 2; ++i)
            KASSERT(thread_create(owner, spinner, (void *)i));
        uint64_t before = timer_ticks();
        while (timer_ticks() - before < 7)
            __asm__ volatile ("pause");
        KASSERT(!progress[0] && !progress[1]);
    }
    // The deferred rotation must run both workers before returning here.
    KASSERT(progress[0] && progress[1] && interrupts_enabled());
    for (unsigned round = 0; round < 4; ++round) {
        uint64_t a = progress[0], b = progress[1];
        uint64_t before = timer_ticks();
        thread_sleep(3);
        uint64_t elapsed = timer_ticks() - before;
        KASSERT(elapsed >= 3 && elapsed <= 13);
        KASSERT(progress[0] > a && progress[1] > b);
    }
    stop = true;
    while (process_thread_count(owner) > 2)
        thread_yield();
}

static unsigned started, awake;
static uint64_t start;

static void sleeper(void *arg)
{
    unsigned id = (uintptr_t)arg;
    KASSERT(started == id);
    thread_sleep(0);
    KASSERT(started == id);
    ++started;

    // Give the first two workers a common deadline and the third a later
    // one. Mask IRQs between sampling the clock and committing the sleep.
    uint64_t flags = irq_save();
    if (!id)
        start = timer_ticks();
    uint64_t delay = id == 2 ? 10 : 5;
    uint64_t elapsed = timer_ticks() - start;
    KASSERT(elapsed < delay);
    thread_sleep(delay - elapsed);
    KASSERT(!interrupts_enabled());
    irq_restore(flags);
    KASSERT(started == 3 && timer_ticks() - start >= delay);
    KASSERT(interrupts_enabled() && awake == id);
    ++awake;
    if (id == 2) {
        KASSERT(process_thread_count(owner) == 2);
        // Only the boot idle thread remains runnable during this sleep.
        uint64_t before = timer_ticks();
        thread_sleep(2);
        KASSERT(timer_ticks() - before >= 2 && interrupts_enabled());
        test_preemption();
        log_info("Scheduler tests passed");
        __asm__ volatile ("outb %0, $0xf4" :: "a"((unsigned char)0x10));
    }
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
    for (uintptr_t i = 0; i < 3; ++i)
        KASSERT(thread_create(owner, sleeper, (void *)i));
    scheduler_run();
}
