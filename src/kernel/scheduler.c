#include "preempt.h"
#include "scheduler.h"
#include "context.h"
#include "irq.h"
#include "panic.h"
#include "pmm.h"
#include "vmm.h"
#include "timer.h"

struct thread {
    struct process *owner;
    struct thread *next;
    enum { FREE, READY, RUNNING, SLEEPING, IDLE, DEAD } state;
    uint64_t remaining;
    void *context;
    thread_entry entry;
    void *arg;
};

// Stack slots are global because all processes share kernel mappings.
struct process {
    struct address_space space;
    uint64_t id;
    unsigned count;
};

static struct process kernel, children[PROCESS_THREAD_LIMIT - 1];
static struct thread threads[PROCESS_THREAD_LIMIT];
static uint64_t next_id = 2;
static struct thread *current, *head, *tail, *retired;

static struct thread *idle;

enum { QUANTUM = 5 };
static unsigned ticks_left, protected_depth;
static bool pending;

static void scheduler_tick(void);

void scheduler_init(void)
{
    KASSERT(!current);
    current = &threads[0];
    current->owner = &kernel;
    current->state = RUNNING;
    kernel.id = 1;
    kernel.count = 1;
    timer_set_tick_handler(scheduler_tick);
}

struct process *process_current(void)
{
    return current->owner;
}

uint64_t process_id(const struct process *process)
{
    return process->id;
}

unsigned process_thread_count(const struct process *process)
{
    return process->count;
}

// Slot zero borrows the boot stack. Each other slot has a guard below it.
static uint64_t stack_base(struct thread *t)
{
    unsigned slot = t - threads;
    return VMM_END - (slot * (THREAD_STACK_PAGES + 1) - 1) * PAGE_SIZE;
}

static void release_pages(uint64_t base, unsigned count)
{
    while (count) {
        uint64_t va = base + --count * PAGE_SIZE;
        uint64_t pa;
        KASSERT(vmm_lookup(va, &pa, 0));
        KASSERT(vmm_unmap(va));
        KASSERT(page_free(pa));
    }
}

static void enqueue(struct thread *t)
{
    t->state = READY;
    t->next = 0;
    if (tail)
        tail->next = t;
    else
        head = t;
    tail = t;
}

// A bounded scan of 15 worker slots keeps IRQ work predictable. Relative
// countdowns also work across timer_ticks() wraparound.
static void scheduler_tick(void)
{
    for (unsigned i = 1; i < PROCESS_THREAD_LIMIT; ++i) {
        struct thread *t = &threads[i];
        if (t->state == SLEEPING && --t->remaining == 0)
            enqueue(t);
    }
    if (idle && current != idle && !pending && --ticks_left == 0) {
        ticks_left = QUANTUM;
        pending = head != 0;
    }
}

// Both switch return paths run this on the incoming stack with IRQs masked.
static void reap(void)
{
    if (retired) {
        KASSERT(retired != current && retired->state == DEAD);
        release_pages(stack_base(retired), THREAD_STACK_PAGES);
        struct process *owner = retired->owner;
        if (--owner->count == 0) {
            KASSERT(owner != &kernel);
            vmm_space_destroy(&owner->space);
            owner->id = 0;
        }
        *retired = (struct thread){0};
        retired = 0;
    }
}

static _Noreturn void start_thread(void)
{
    reap();
    irq_enable();
    current->entry(current->arg);
    thread_exit();
}

static bool create_thread(struct process *owner, thread_entry entry, void *arg)
{
    unsigned slot = 1;
    while (slot < PROCESS_THREAD_LIMIT && threads[slot].state != FREE)
        ++slot;
    if (slot == PROCESS_THREAD_LIMIT)
        return false;

    struct thread *t = &threads[slot];
    t->owner = owner;
    uint64_t base = stack_base(t);
    KASSERT(!vmm_lookup(base - PAGE_SIZE, 0, 0));
    for (unsigned i = 0; i < THREAD_STACK_PAGES; ++i) {
        uint64_t pa = page_alloc();
        if (!pa || !vmm_map(base + i * PAGE_SIZE, pa, VMM_WRITE)) {
            if (pa)
                KASSERT(page_free(pa));
            release_pages(base, i);
            t->owner = 0;
            return false;
        }
    }
    t->entry = entry;
    t->arg = arg;
    t->context = context_create((void *)(base + THREAD_STACK_PAGES * PAGE_SIZE), start_thread);
    // The tick scan ignores FREE slots. Publish only the completed stack.
    uint64_t flags = irq_save();
    ++owner->count;
    enqueue(t);
    irq_restore(flags);
    return true;
}

bool thread_create(struct process *owner, thread_entry entry, void *arg)
{
    PREEMPT_GUARD();
    KASSERT(current && !irq_in_handler());
    return owner == current->owner && entry && create_thread(owner, entry, arg);
}

uint64_t process_spawn(thread_entry entry, void *arg)
{
    PREEMPT_GUARD();
    KASSERT(current && !irq_in_handler());
    if (!entry || !next_id)
        return 0;
    for (unsigned i = 0; i < PROCESS_THREAD_LIMIT - 1; ++i) {
        struct process *child = &children[i];
        if (child->id)
            continue;
        if (!vmm_space_create(&child->space))
            return 0;
        if (!create_thread(child, entry, arg)) {
            vmm_space_destroy(&child->space);
            return 0;
        }
        child->id = next_id++;
        return child->id;
    }
    return 0;
}

static void dispatch(void)
{
    struct thread *old = current;
    if (head) {
        KASSERT(head->state == READY);
        current = head;
        head = head->next;
        if (!head)
            tail = 0;
        current->next = 0;
    } else {
        KASSERT(idle && idle->state == IDLE);
        current = idle;
    }
    current->state = RUNNING;
    pending = false;
    ticks_left = QUANTUM;
    // Both stacks remain mapped across the address-space switch.
    if (old->owner != current->owner)
        vmm_space_activate(current->owner == &kernel ? 0 : &current->owner->space);
    context_switch(&old->context, current->context);
    reap();
}

void scheduler_irq_exit(void)
{
    if (pending && !protected_depth) {
        enqueue(current);
        dispatch();
    }
}

bool preempt_disable(void)
{
    // Already serialized during boot, stack reclamation and panic output.
    if (!irq_enabled())
        return false;
    uint64_t flags = irq_save();
    ++protected_depth;
    irq_restore(flags);
    return true;
}

void preempt_restore(bool *active)
{
    if (!*active)
        return;
    uint64_t flags = irq_save();
    --protected_depth;
    scheduler_irq_exit();
    irq_restore(flags);
}

_Noreturn void scheduler_run(void)
{
    KASSERT(current == &threads[0] && !irq_in_handler() && !protected_depth);
    irq_save();
    idle = current;
    for (;;) {
        while (!head)
            irq_wait();
        idle->state = IDLE;
        dispatch();
    }
}

void thread_sleep(uint64_t ticks)
{
    KASSERT(current && current != &threads[0] && !irq_in_handler() && !protected_depth);
    if (!ticks)
        return;
    uint64_t flags = irq_save();
    current->remaining = ticks;
    current->state = SLEEPING;
    dispatch();
    irq_restore(flags);
}

void thread_yield(void)
{
    KASSERT(current && !irq_in_handler() && !protected_depth);
    uint64_t flags = irq_save();
    if (head) {
        enqueue(current);
        dispatch();
    }
    irq_restore(flags);
}

_Noreturn void thread_exit(void)
{
    KASSERT(current && current != &threads[0] && !irq_in_handler() && !protected_depth);
    irq_save();
    current->state = DEAD;
    retired = current;
    dispatch();
    panic("Dead thread resumed");
}
