#pragma once
#include <stdint.h>

struct boot_info {
    const void *memory_map;
    uint64_t map_size;
    uint64_t descriptor_size;
    uint32_t descriptor_version;
};
