#include "direct.h"
#include "preempt.h"
#include "bootinfo.h"
#include "pmm.h"

enum { EFI_CONVENTIONAL_MEMORY = 7 };

// UEFI memory descriptor v1. Firmware may append padding between entries.
struct descriptor {
    uint32_t type, padding;
    uint64_t physical, virtual_start, pages, attributes;
};

// Each conventional range stores its own metadata in its first pages.
// All bits before hint are allocated, so a free can rewind the search.
struct region {
    struct region *next;
    uint64_t base, count, hint;
    uint8_t used[];
};

static struct region *regions;

static void add_region(uint64_t base, uint64_t pages)
{
    if (!pages || base % PAGE_SIZE || base >= DIRECT_SIZE || pages > (DIRECT_SIZE - base) / PAGE_SIZE)
        return;
    if (!base) {
        base += PAGE_SIZE;
        --pages;
    }

    uint64_t bytes = sizeof(struct region) + (pages + 7) / 8;
    uint64_t reserved = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    if (reserved >= pages)
        return;

    struct region *r = phys_to_virt(base);
    r->base = base + reserved * PAGE_SIZE;
    r->count = pages - reserved;
    r->hint = 0;
    for (uint64_t i = 0; i < (r->count + 7) / 8; ++i)
        r->used[i] = 0;
    r->next = regions;
    regions = r;
}

bool pmm_init(const struct boot_info *boot)
{
    uint64_t stride = boot->descriptor_size;
    if (regions || !boot->memory_map || boot->descriptor_version != 1 ||
        stride < sizeof(struct descriptor) || stride % 8 || boot->map_size % stride)
        return false;

    const uint8_t *map = boot->memory_map;
    for (uint64_t offset = 0; offset < boot->map_size; offset += stride) {
        const struct descriptor *d = (const void *)(map + offset);
        // Loader code/data include the kernel, boot info and memory map.
        if (d->type == EFI_CONVENTIONAL_MEMORY)
            add_region(d->physical, d->pages);
    }
    return regions != 0;
}

uint64_t page_alloc(void)
{
    PREEMPT_GUARD();
    for (struct region *r = regions; r; r = r->next) {
        while (r->hint < r->count) {
            uint64_t i = r->hint++;
            uint8_t mask = 1u << (i % 8);
            if (!(r->used[i / 8] & mask)) {
                r->used[i / 8] |= mask;
                return r->base + i * PAGE_SIZE;
            }
        }
    }
    return 0;
}

bool page_free(uint64_t address)
{
    PREEMPT_GUARD();
    if (address % PAGE_SIZE)
        return false;
    for (struct region *r = regions; r; r = r->next) {
        if (address < r->base)
            continue;
        uint64_t i = (address - r->base) / PAGE_SIZE;
        if (i >= r->count)
            continue;
        uint8_t mask = 1u << (i % 8);
        if (!(r->used[i / 8] & mask))
            return false;
        r->used[i / 8] &= ~mask;
        if (i < r->hint)
            r->hint = i;
        return true;
    }
    return false;
}

bool pmm_visit_regions(bool (*visit)(uint64_t base, uint64_t bytes))
{
    for (struct region *r = regions; r; r = r->next)
        if (!visit(direct_phys(r), r->base - direct_phys(r) + r->count * PAGE_SIZE))
            return false;
    return regions != 0;
}
