#include <assert.h>
#include "bootinfo.h"
#include "pmm.h"

_Alignas(PAGE_SIZE) static uint8_t ram[16][PAGE_SIZE];

int main(void)
{
    // Padded UEFI descriptors with a loader-owned hole between two ranges.
    uint64_t map[][6] = {
        {7, (uintptr_t)ram[0], 0, 11},
        {2, (uintptr_t)ram[11], 0, 2},
        {7, (uintptr_t)ram[13], 0, 3},
    };
    struct boot_info boot = {map, sizeof(map), sizeof(map[0]), 1, {0}};
    assert(pmm_init(&boot));
    assert(!page_free(0));
    assert(!page_free((uintptr_t)ram[1]));

    bool seen[16] = {0};
    for (unsigned i = 0; i < 12; ++i) {
        uint64_t page = page_alloc();
        assert(page && page % PAGE_SIZE == 0);
        uint64_t index = (page - (uintptr_t)ram) / PAGE_SIZE;
        assert((index >= 1 && index <= 10) || index == 14 || index == 15);
        assert(!seen[index]);
        seen[index] = true;
    }
    assert(!page_alloc());
    assert(!page_free((uintptr_t)ram[0]));
    assert(!page_free((uintptr_t)ram[11]));
    uint64_t page = (uintptr_t)ram[9];
    assert(!page_free(page + 1));
    assert(page_free(page));
    assert(!page_free(page));
    assert(page_alloc() == page);
    assert(!page_alloc());
}
