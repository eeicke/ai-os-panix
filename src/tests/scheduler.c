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

static volatile uint64_t *const private_word = (void *)PRIVATE_BASE;
static volatile uint64_t *const shared_word = (void *)VMM_BASE;
static volatile unsigned done;
static uint64_t pids[2];

static void sibling(void *arg)
{
    uintptr_t id = (uintptr_t)arg;
    KASSERT(process_id(process_current()) == pids[id]);
    KASSERT(*private_word == pids[id]);
    *private_word += 100;
    while (process_thread_count(process_current()) > 1)
        thread_yield();
    thread_sleep(1);
    KASSERT(*private_word == pids[id] + 100);
    KASSERT(*shared_word == 42);
    // Report completion and exit atomically so the observer sees reclaimed frames.
    irq_save();
    ++done;
    thread_exit();
}

static void child(void *arg)
{
    uintptr_t id = (uintptr_t)arg;
    struct process *self = process_current();
    KASSERT(process_id(self) == pids[id] && process_thread_count(self) == 1);
    KASSERT(!vmm_private_alloc(PRIVATE_END) && !vmm_private_alloc(PRIVATE_BASE + 1));
    KASSERT(vmm_private_alloc(PRIVATE_BASE) && !*private_word);
    KASSERT(!vmm_private_alloc(PRIVATE_BASE));
    KASSERT(vmm_private_alloc(PRIVATE_END - PAGE_SIZE));
    *private_word = pids[id];
    KASSERT(*shared_word == 42);
    // Force timer preemption between the two processes at the same VA.
    KASSERT(spin_until_stopped(&progress[id], &stop));
    KASSERT(*private_word == pids[id]);
    {
        PREEMPT_GUARD();
        KASSERT(thread_create(self, sibling, arg));
        KASSERT(process_thread_count(self) == 2);
    }
    while (*private_word == pids[id])
        thread_yield();
    KASSERT(*private_word == pids[id] + 100);
}

static void test_processes(void)
{
    // The PMM returns the first free frames in order. Sample more frames
    // than the two processes, four stacks and shared mapping can consume.
    uint64_t frames[40];
    for (unsigned i = 0; i < 40; ++i)
        KASSERT((frames[i] = page_alloc()));
    for (unsigned i = 0; i < 40; ++i)
        KASSERT(page_free(frames[i]));

    KASSERT(!vmm_private_alloc(PRIVATE_BASE) && !process_spawn(0, 0));
    done = 0;
    stop = false;
    progress[0] = progress[1] = 0;
    {
        PREEMPT_GUARD();
        uint64_t previous = pids[1];
        pids[0] = process_spawn(child, 0);
        pids[1] = process_spawn(child, (void *)1);
        KASSERT(pids[0] > previous && pids[1] > pids[0]);
        KASSERT(pids[0] != process_id(owner));
        // Create a new kernel subtree after both roots already exist.
        uint64_t shared = page_alloc();
        KASSERT(shared && vmm_map(VMM_BASE, shared, VMM_WRITE));
        *shared_word = 42;
    }
    thread_sleep(3);
    KASSERT(progress[0] && progress[1]);
    stop = true;
    while (done != 2)
        thread_sleep(1);
    uint64_t pa;
    KASSERT(vmm_lookup(VMM_BASE, &pa, 0) && vmm_unmap(VMM_BASE) && page_free(pa));
    for (unsigned i = 0; i < 40; ++i)
        KASSERT(page_alloc() == frames[i]);
    for (unsigned i = 0; i < 40; ++i)
        KASSERT(page_free(frames[i]));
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
        test_processes();
        test_processes();
        log_info("Scheduler tests passed");
        __asm__ volatile ("outb %0, $0xf4" :: "a"((unsigned char)0x10));
    }
}

void kernel_main(const struct boot_info *boot)
{
    platform_init();
    KASSERT(pmm_init(boot) && vmm_init(boot));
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
        KASSERT(!process_spawn(immediate, 0));
        finished = 0;
        thread_yield();
        KASSERT(finished == count && process_thread_count(owner) == 1);
    }
    KASSERT(interrupts_enabled());
    for (uintptr_t i = 0; i < 3; ++i)
        KASSERT(thread_create(owner, sleeper, (void *)i));
    scheduler_run();
}
