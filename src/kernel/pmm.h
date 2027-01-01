#pragma once
#include <stdbool.h>
#include <stdint.h>

struct boot_info;

#define PAGE_SIZE 4096u

// Initialize once during single-core boot, while RAM is identity mapped.
bool pmm_init(const struct boot_info *boot);

// Returns an uncleared physical page address, or zero on exhaustion.
uint64_t page_alloc(void);

// Rejects unaligned, unmanaged and already-free pages.
bool page_free(uint64_t address);

// Visit managed RAM including allocator metadata during early boot.
bool pmm_visit_regions(bool (*visit)(uint64_t base, uint64_t bytes));
