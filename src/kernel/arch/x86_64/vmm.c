#include "preempt.h"
#include <cpuid.h>
#include "pmm.h"
#include "vmm.h"

#define PRESENT 1ull
#define WRITABLE 2ull
#define NX (1ull << 63)
#define ADDRESS 0x000ffffffffff000ull
#define ENTRIES 512

static uint64_t *root;
static uint64_t physical_limit;

// Table frames are accessible through the inherited identity mapping.
static uint64_t *new_table(void)
{
    uint64_t *table = (void *)page_alloc();
    if (table)
        for (unsigned i = 0; i < ENTRIES; ++i)
            table[i] = 0;
    return table;
}

bool vmm_init(void)
{
    uint64_t cr0, cr3, cr4;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    __asm__ volatile ("mov %%cr4, %0" : "=r"(cr4));
    if (root || (cr4 & (1u << 12))) // Four levels only.
        return false;

    unsigned a, b, c, d;
    if (!__get_cpuid(0x80000001, &a, &b, &c, &d) || !(d & (1u << 20)))
        return false; // Require NX for data pages.
    if (!__get_cpuid(0x80000008, &a, &b, &c, &d))
        return false;
    physical_limit = 1ull << (a & 0xff);

    const uint64_t *boot = (void *)(cr3 & ADDRESS);
    for (unsigned i = (VMM_BASE >> 39) & 511; i < ((VMM_END >> 39) & 511); ++i)
        if (boot[i] & PRESENT)
            return false;

    root = new_table();
    if (!root)
        return false;
    for (unsigned i = 0; i < ENTRIES; ++i)
        root[i] = boot[i];

    // Enable EFER.NXE and enforce read-only mappings in supervisor mode.
    __asm__ volatile ("rdmsr" : "=a"(a), "=d"(d) : "c"(0xc0000080u));
    __asm__ volatile ("wrmsr" :: "c"(0xc0000080u), "a"(a | (1u << 11)), "d"(d) : "memory");
    __asm__ volatile ("mov %0, %%cr0" :: "r"(cr0 | (1ull << 16)) : "memory");
    __asm__ volatile ("mov %0, %%cr3" :: "r"(root) : "memory");
    return true;
}

struct path {
    uint64_t *table[4];
    uint64_t *entry[4];
};

// Only private, 4 KiB mappings are walked. Never edit firmware subtrees.
static bool walk(uint64_t va, bool create, struct path *path)
{
    if (!root || va < VMM_BASE || va >= VMM_END)
        return false;
    path->table[0] = root;
    unsigned first_new = 4;
    for (unsigned level = 0; level < 4; ++level) {
        unsigned index = (va >> (39 - 9 * level)) & 511;
        uint64_t *entry = &path->table[level][index];
        path->entry[level] = entry;
        if (level == 3) {
            if (first_new != 4)
                *path->entry[first_new] = (uint64_t)path->table[first_new + 1] |
                                          PRESENT | WRITABLE;
            return true;
        }
        if (!(*entry & PRESENT)) {
            if (!create)
                return false;
            uint64_t *child = new_table();
            if (!child) {
                while (level > first_new)
                    page_free((uint64_t)path->table[level--]);
                return false;
            }
            // Publish the first new link only once all allocations succeed.
            if (first_new == 4)
                first_new = level;
            else
                *entry = (uint64_t)child | PRESENT | WRITABLE;
            path->table[level + 1] = child;
            continue;
        }
        path->table[level + 1] = (void *)(*entry & ADDRESS);
    }
    return false;
}

static void invalidate(uint64_t va)
{
    __asm__ volatile ("invlpg (%0)" :: "r"(va) : "memory");
}

static bool install(uint64_t va, uint64_t pa, unsigned flags, bool create)
{
    struct path path;
    if ((va | pa) % PAGE_SIZE || pa >= physical_limit ||
        (flags & ~(VMM_WRITE | VMM_EXEC)) || !walk(va, create, &path))
        return false;
    uint64_t *entry = path.entry[3];
    if (!!(*entry & PRESENT) == create)
        return false;
    *entry = pa | PRESENT | ((flags & VMM_WRITE) ? WRITABLE : 0) |
             ((flags & VMM_EXEC) ? 0 : NX);
    invalidate(va);
    return true;
}

bool vmm_map(uint64_t va, uint64_t pa, unsigned flags)
{
    PREEMPT_GUARD();
    return install(va, pa, flags, true);
}

bool vmm_remap(uint64_t va, uint64_t pa, unsigned flags)
{
    PREEMPT_GUARD();
    return install(va, pa, flags, false);
}

bool vmm_lookup(uint64_t va, uint64_t *pa, unsigned *flags)
{
    PREEMPT_GUARD();
    struct path path;
    if (!walk(va, false, &path))
        return false;
    uint64_t entry = *path.entry[3];
    if (!(entry & PRESENT))
        return false;
    if (pa)
        *pa = (entry & ADDRESS) | (va % PAGE_SIZE);
    if (flags)
        *flags = ((entry & WRITABLE) ? VMM_WRITE : 0) | ((entry & NX) ? 0 : VMM_EXEC);
    return true;
}

bool vmm_protect(uint64_t va, unsigned flags)
{
    PREEMPT_GUARD();
    uint64_t pa;
    return vmm_lookup(va, &pa, 0) && vmm_remap(va, pa, flags);
}

bool vmm_unmap(uint64_t va)
{
    PREEMPT_GUARD();
    struct path path;
    if (va % PAGE_SIZE || !walk(va, false, &path) || !(*path.entry[3] & PRESENT))
        return false;
    *path.entry[3] = 0;
    unsigned level = 3;
    while (level) {
        unsigned i = 0;
        while (i < ENTRIES && !(path.table[level][i] & PRESENT))
            ++i;
        if (i != ENTRIES)
            break;
        *path.entry[--level] = 0;
    }
    invalidate(va);
    for (unsigned i = 3; i > level; --i)
        page_free((uint64_t)path.table[i]);
    return true;
}
