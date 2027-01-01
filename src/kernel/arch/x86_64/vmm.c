#include "direct.h"
#include "bootinfo.h"
#include "panic.h"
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

// The root occupies a page. Track child roots separately so newly created
// and pruned kernel PML4 entries can be mirrored into every address space.
static struct address_space *spaces, *active;

static void share_entry(uint64_t va)
{
    unsigned index = (va >> 39) & 511;
    for (struct address_space *s = spaces; s; s = s->next)
        s->table[index] = root[index];
}

// Both boot and permanent mappings provide direct access to PMM frames.
static uint64_t *zeroed_page(void)
{
    uint64_t pa = page_alloc();
    uint64_t *table = pa ? phys_to_virt(pa) : 0;
    if (table)
        for (unsigned i = 0; i < ENTRIES; ++i)
            table[i] = 0;
    return table;
}

static bool map_direct(uint64_t base, uint64_t bytes);
static bool map_image(void);

bool vmm_init(const struct boot_info *boot)
{
    uint64_t cr0, cr4;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    __asm__ volatile ("mov %%cr4, %0" : "=r"(cr4));
    if (root || (cr4 & (1u << 12))) // Four levels only.
        return false;

    unsigned a, b, c, d;
    if (!__get_cpuid(0x80000001, &a, &b, &c, &d) || !(d & (1u << 20)))
        return false; // Require NX for data pages.
    if (!__get_cpuid(0x80000008, &a, &b, &c, &d))
        return false;
    physical_limit = 1ull << (a & 0xff);

    root = zeroed_page();
    if (!root || !map_image() || !pmm_visit_regions(map_direct) ||
        !map_direct(direct_phys(boot), sizeof(*boot)) ||
        !map_direct(direct_phys(boot->memory_map), boot->map_size))
        return false;
    const struct framebuffer *fb = &boot->framebuffer;
    if (fb->pixel_format != PIXEL_NONE && !map_direct(fb->base_address, fb->size))
        return false;

    // Drop any global translations left by firmware.
    if (cr4 & (1u << 7))
        __asm__ volatile ("mov %0, %%cr4" :: "r"(cr4 & ~(1ull << 7)) : "memory");
    // Enable EFER.NXE and enforce read-only mappings in supervisor mode.
    __asm__ volatile ("rdmsr" : "=a"(a), "=d"(d) : "c"(0xc0000080u));
    __asm__ volatile ("wrmsr" :: "c"(0xc0000080u), "a"(a | (1u << 11)), "d"(d) : "memory");
    __asm__ volatile ("mov %0, %%cr0" :: "r"(cr0 | (1ull << 16)) : "memory");
    __asm__ volatile ("mov %0, %%cr3" :: "r"(direct_phys(root)) : "memory");
    return true;
}

struct path {
    uint64_t *table[4];
    uint64_t *entry[4];
};

// Callers validate the range before walking a four-level, 4 KiB mapping.
static bool walk(uint64_t *table, uint64_t va, bool create, struct path *path)
{
    path->table[0] = table;
    unsigned first_new = 4;
    for (unsigned level = 0; level < 4; ++level) {
        unsigned index = (va >> (39 - 9 * level)) & 511;
        uint64_t *entry = &path->table[level][index];
        path->entry[level] = entry;
        if (level == 3) {
            if (first_new != 4)
                *path->entry[first_new] = direct_phys(path->table[first_new + 1]) |
                                          PRESENT | WRITABLE;
            return true;
        }
        if (!(*entry & PRESENT)) {
            if (!create)
                return false;
            uint64_t *child = zeroed_page();
            if (!child) {
                while (level > first_new)
                    page_free(direct_phys(path->table[level--]));
                return false;
            }
            // Publish the first new link only once all allocations succeed.
            if (first_new == 4)
                first_new = level;
            else
                *entry = direct_phys(child) | PRESENT | WRITABLE;
            path->table[level + 1] = child;
            continue;
        }
        path->table[level + 1] = phys_to_virt(*entry & ADDRESS);
    }
    return false;
}

static bool map_range(uint64_t start, uint64_t end, uint64_t flags)
{
    for (uint64_t va = start; va < end; va += PAGE_SIZE) {
        struct path path;
        if (!walk(root, va, true, &path))
            return false;
        uint64_t pa = va >= IMAGE_VA ? va - IMAGE_VA + IMAGE_PA : va - DIRECT_BASE;
        uint64_t value = pa | PRESENT | flags;
        if (*path.entry[3] && *path.entry[3] != value)
            return false;
        *path.entry[3] = value;
    }
    return true;
}

static bool map_direct(uint64_t base, uint64_t bytes)
{
    if (base < PAGE_SIZE || base >= DIRECT_SIZE || bytes > DIRECT_SIZE - base)
        return false;
    return map_range(DIRECT_BASE + (base & ADDRESS), DIRECT_BASE + base + bytes, WRITABLE | NX);
}

static bool map_image(void)
{
    extern char image_start[], ro_start[], rw_start[], stack_guard[], stack_top[];
    return map_range((uintptr_t)image_start, (uintptr_t)ro_start, 0) &&
           map_range((uintptr_t)ro_start, (uintptr_t)rw_start, NX) &&
           map_range((uintptr_t)rw_start, (uintptr_t)stack_guard, NX | WRITABLE) &&
           map_range((uintptr_t)stack_guard + PAGE_SIZE, (uintptr_t)stack_top, NX | WRITABLE);
}

static bool kernel_walk(uint64_t va, bool create, struct path *path)
{
    if (!root || va < VMM_BASE || va >= VMM_END || !walk(root, va, create, path))
        return false;
    if (create)
        share_entry(va);
    return true;
}

static void invalidate(uint64_t va)
{
    __asm__ volatile ("invlpg (%0)" :: "r"(va) : "memory");
}

static bool install(uint64_t va, uint64_t pa, unsigned flags, bool create)
{
    struct path path;
    if ((va | pa) % PAGE_SIZE || pa >= physical_limit ||
        (flags & ~(VMM_WRITE | VMM_EXEC)) || !kernel_walk(va, create, &path))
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
    if (!kernel_walk(va, false, &path))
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
    if (va % PAGE_SIZE || !kernel_walk(va, false, &path) || !(*path.entry[3] & PRESENT))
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
    if (level == 0)
        share_entry(va);
    invalidate(va);
    for (unsigned i = 3; i > level; --i)
        page_free(direct_phys(path.table[i]));
    return true;
}

bool vmm_space_create(struct address_space *space)
{
    PREEMPT_GUARD();
    space->table = zeroed_page();
    if (!space->table)
        return false;
    for (unsigned i = 0; i < ENTRIES; ++i)
        space->table[i] = root[i];
    space->next = spaces;
    spaces = space;
    return true;
}

void vmm_space_activate(struct address_space *space)
{
    if (space == active)
        return;
    active = space;
    uint64_t *table = space ? space->table : root;
    __asm__ volatile ("mov %0, %%cr3" :: "r"(direct_phys(table)) : "memory");
}

bool vmm_private_alloc(uint64_t va)
{
    PREEMPT_GUARD();
    if (!active || va < PRIVATE_BASE || va >= PRIVATE_END || va % PAGE_SIZE)
        return false;
    uint64_t *page = zeroed_page();
    if (!page)
        return false;
    struct path path;
    if (!walk(active->table, va, true, &path) || (*path.entry[3] & PRESENT)) {
        KASSERT(page_free(direct_phys(page)));
        return false;
    }
    *path.entry[3] = direct_phys(page) | PRESENT | WRITABLE | NX;
    invalidate(va);
    return true;
}

void vmm_space_destroy(struct address_space *space)
{
    PREEMPT_GUARD();
    KASSERT(space && space != active);
    struct address_space **link = &spaces;
    while (*link != space) {
        KASSERT(*link);
        link = &(*link)->next;
    }
    *link = space->next;

    // The private window fits exactly one leaf table. All other root
    // entries belong to the kernel and outlive this address space.
    _Static_assert(PRIVATE_BASE % (512 * PAGE_SIZE) == 0 &&
                   PRIVATE_END - PRIVATE_BASE == 512 * PAGE_SIZE, "private window");
    struct path path;
    if (walk(space->table, PRIVATE_BASE, false, &path)) {
        for (unsigned i = 0; i < ENTRIES; ++i) {
            uint64_t entry = path.table[3][i];
            if (entry & PRESENT)
                KASSERT(page_free(entry & ADDRESS));
        }
        for (unsigned level = 3; level; --level)
            KASSERT(page_free(direct_phys(path.table[level])));
    }
    KASSERT(page_free(direct_phys(space->table)));
    *space = (struct address_space){0};
}
