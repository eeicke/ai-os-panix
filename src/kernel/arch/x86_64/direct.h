#pragma once
#include <stdint.h>

#define IMAGE_PA UINT64_C(0x02000000)
#define IMAGE_VA UINT64_C(0xffffffff80000000)
#define DIRECT_BASE UINT64_C(0xffff800000000000)
#define DIRECT_SIZE (UINT64_C(1) << 46)

static inline void *phys_to_virt(uint64_t pa)
{
    return (void *)(DIRECT_BASE + pa);
}

static inline uint64_t direct_phys(const void *ptr)
{
    return (uintptr_t)ptr - DIRECT_BASE;
}
