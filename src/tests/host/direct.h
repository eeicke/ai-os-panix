#pragma once
#include <stdint.h>

// Hosted tests use buffers in the test process as physical memory.
#define DIRECT_SIZE UINT64_MAX
static inline void *phys_to_virt(uint64_t pa) { return (void *)pa; }
static inline uint64_t direct_phys(const void *ptr) { return (uintptr_t)ptr; }
