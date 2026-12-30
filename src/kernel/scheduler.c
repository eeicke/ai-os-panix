#include "scheduler.h"
#include "context.h"
#include "irq.h"
#include "panic.h"
#include "pmm.h"
#include "vmm.h"


struct thread {
    struct process *owner;
    struct thread *next;
    enum { FREE, READY, RUNNING, DEAD } state;
    void *context;
    thread_entry entry;
    void *arg;
};

// The kernel process owns the active kernel address space and its thread slots.
struct process {
    struct thread threads[PROCESS_THREAD_LIMIT];
    unsigned count;
};

static struct process kernel;
static struct thread *current, *head, *tail, *retired;

void scheduler_init(void)
{
    KASSERT(!current);
    current = &kernel.threads[0];
    current->owner = &kernel;
    current->state = RUNNING;
    kernel.count = 1;
}

struct process *process_current(void)
{
    return current->owner;
}

unsigned process_thread_count(const struct process *process)
{
    return process->count;
}

// Slot zero borrows the boot stack. Each other slot has a guard below it.
static uint64_t stack_base(struct thread *t)
{
    unsigned slot = t - t->owner->threads;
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

// Both switch return paths run this on the incoming stack with IRQs masked.
static void reap(void)
{
    if (retired) {
        KASSERT(retired != current && retired->state == DEAD);
        release_pages(stack_base(retired), THREAD_STACK_PAGES);
        --retired->owner->count;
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

bool thread_create(struct process *owner, thread_entry entry, void *arg)
{
    KASSERT(current && !irq_in_handler());
    if (owner != &kernel || !entry)
        return false;
    uint64_t flags = irq_save();
    unsigned slot = 1;
    while (slot < PROCESS_THREAD_LIMIT && owner->threads[slot].state != FREE)
        ++slot;
    if (slot == PROCESS_THREAD_LIMIT) {
        irq_restore(flags);
        return false;
    }

    struct thread *t = &owner->threads[slot];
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
            irq_restore(flags);
            return false;
        }
    }
    t->entry = entry;
    t->arg = arg;
    t->context = context_create((void *)(base + THREAD_STACK_PAGES * PAGE_SIZE), start_thread);
    ++owner->count;
    enqueue(t);
    irq_restore(flags);
    return true;
}

static void dispatch(void)
{
    struct thread *old = current;
    KASSERT(head && head->state == READY);
    current = head;
    head = head->next;
    if (!head)
        tail = 0;
    current->next = 0;
    current->state = RUNNING;
    context_switch(&old->context, current->context);
    reap();
}

void thread_yield(void)
{
    KASSERT(current && !irq_in_handler());
    uint64_t flags = irq_save();
    if (head) {
        enqueue(current);
        dispatch();
    }
    irq_restore(flags);
}

_Noreturn void thread_exit(void)
{
    KASSERT(current && current != &kernel.threads[0] && !irq_in_handler());
    irq_save();
    current->state = DEAD;
    retired = current;
    dispatch();
    panic("Dead thread resumed");
}
