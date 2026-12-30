#pragma once
#include <stdint.h>

// Four bytes per pixel, in memory order. NONE means serial only.
enum pixel_format {
    PIXEL_NONE,
    PIXEL_RGBX,
    PIXEL_BGRX,
};

struct framebuffer {
    uint64_t base_address; // Physical address
    uint64_t size;         // Bytes
    uint32_t width;
    uint32_t height;
    uint32_t pixels_per_scanline;
    enum pixel_format pixel_format;
};

struct boot_info {
    const void *memory_map;
    uint64_t map_size;
    uint64_t descriptor_size;
    uint32_t descriptor_version;
    struct framebuffer framebuffer;
};
