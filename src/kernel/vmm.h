#pragma once
#include <stdbool.h>
#include <stdint.h>

// Kernel-only, single CPU. The architecture reserves [BASE, END) for mappings.
#define VMM_BASE UINT64_C(0xffffc00000000000)
// The scheduler reserves the top of this window for guarded thread stacks.
// See stack_base in scheduler.c for the slot layout.
#define VMM_END  UINT64_C(0xffffe00000000000)

enum {
    VMM_READ = 0, // All present pages are readable.
    VMM_WRITE = 1,
    VMM_EXEC = 2,
};

struct boot_info;
bool vmm_init(const struct boot_info *boot);
// Addresses must be page aligned. Map fails if already present. Data frames
// remain caller-owned, including after unmap or replacement.
bool vmm_map(uint64_t va, uint64_t pa, unsigned flags);
bool vmm_remap(uint64_t va, uint64_t pa, unsigned flags);
bool vmm_protect(uint64_t va, unsigned flags);
bool vmm_unmap(uint64_t va);
// Accepts byte addresses in the managed range. Both outputs are optional.
bool vmm_lookup(uint64_t va, uint64_t *pa, unsigned *flags);

// Scheduler-owned. NULL selects the permanent kernel address space.
struct address_space {
    uint64_t *table;
    struct address_space *next;
};

bool vmm_space_create(struct address_space *space);
void vmm_space_activate(struct address_space *space);
void vmm_space_destroy(struct address_space *space);

// One supervisor-only 2 MiB window per child process. Allocations are
// zero-filled, writable and NX, and reclaimed on last-thread exit.
#define PRIVATE_BASE UINT64_C(0x00007f8000000000)
#define PRIVATE_END  (PRIVATE_BASE + 0x200000)
bool vmm_private_alloc(uint64_t va);
