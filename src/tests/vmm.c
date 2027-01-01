#include "direct.h"
#include "bootinfo.h"
#include "log.h"
#include "platform.h"
#include "pmm.h"
#include "vmm.h"

#define CHECK(expr) do { if (!(expr)) { log_error(#expr); return; } } while (0)

// Inspect the active hardware tables independently of the VMM window API.
static uint64_t leaf(uint64_t va)
{
    uint64_t entry;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(entry));
    for (int shift = 39; shift >= 12; shift -= 9) {
        uint64_t *table = phys_to_virt(entry & 0x000ffffffffff000ull);
        entry = table[(va >> shift) & 511];
        if (!(entry & 1))
            return 0;
    }
    return entry;
}

void kernel_main(const struct boot_info *boot)
{
    platform_init();
    CHECK(pmm_init(boot));
    CHECK(vmm_init(boot));
    extern char ro_start[], rw_start[], stack_guard[], stack_top[];
    uintptr_t rip, rsp;
    __asm__ volatile ("lea 0(%%rip), %0; mov %%rsp, %1" : "=r"(rip), "=r"(rsp));
    CHECK(rip >= IMAGE_VA && rip < (uintptr_t)ro_start);
    CHECK(rsp > (uintptr_t)stack_guard + PAGE_SIZE && rsp < (uintptr_t)stack_top);
    CHECK((uintptr_t)stack_top % 16 == 0);
    CHECK(!leaf(0) && !leaf(IMAGE_PA) && !leaf((uintptr_t)stack_guard));
    const uint64_t nx = 1ull << 63, mask = nx | 3;
    CHECK((leaf(IMAGE_VA) & ~0xfffull) == IMAGE_PA);
    CHECK((leaf(IMAGE_VA) & mask) == 1);
    CHECK((leaf((uintptr_t)ro_start) & mask) == (nx | 1));
    CHECK((leaf((uintptr_t)rw_start) & mask) == (nx | 3));
    CHECK((leaf(rsp) & mask) == (nx | 3));
    CHECK(leaf((uintptr_t)boot) && leaf((uintptr_t)boot->memory_map));
    uint64_t a = page_alloc(), b = page_alloc();
    CHECK(a && b && a != b);
    CHECK(!leaf(a) && (leaf(DIRECT_BASE + a) & mask) == (nx | 3));
    uint64_t va = VMM_BASE;
    volatile uint64_t *alias = (void *)va;
    CHECK(!vmm_map(va + 1, a, VMM_WRITE));
    CHECK(!vmm_map(va, a + 1, VMM_WRITE));
    CHECK(!vmm_map(VMM_END, a, VMM_WRITE));
    CHECK(!vmm_map(a, b, VMM_WRITE));
    CHECK(!vmm_remap(va, a, VMM_READ));
    CHECK(vmm_map(va, a, VMM_WRITE));
    CHECK(!vmm_map(va, b, VMM_READ));
    *alias = 42;
    CHECK(*(volatile uint64_t *)phys_to_virt(a) == 42);
    uint64_t pa;
    unsigned flags;
    CHECK(vmm_lookup(va + 7, &pa, &flags) && pa == a + 7 && flags == VMM_WRITE);
    CHECK(vmm_protect(va, VMM_EXEC));
    CHECK(vmm_lookup(va, &pa, &flags) && pa == a && flags == VMM_EXEC);
    *(volatile uint64_t *)phys_to_virt(b) = 99;
    CHECK(vmm_remap(va, b, VMM_READ));
    CHECK(*alias == 99);
    CHECK(vmm_map(va + PAGE_SIZE, a, VMM_READ));
    CHECK(vmm_unmap(va));
    CHECK(!vmm_lookup(va, 0, 0) && !vmm_unmap(va));
    CHECK(*(volatile uint64_t *)(va + PAGE_SIZE) == 42);
    CHECK(vmm_unmap(va + PAGE_SIZE));
    CHECK(vmm_map(va, a, VMM_WRITE));
    CHECK(*alias == 42);
    CHECK(vmm_unmap(va));
    CHECK(page_free(a) && page_free(b));
    // Leave only two frames for a mapping that needs three new tables.
    while (page_alloc()) {}
    CHECK(page_free(a) && page_free(b));
    CHECK(!vmm_map(va, 0, VMM_READ));
    CHECK(!vmm_lookup(va, 0, 0));
    CHECK(page_alloc() && page_alloc() && !page_alloc());
    log_info("VMM tests passed");
    // QEMU isa-debug-exit returns (value << 1) | 1.
    __asm__ volatile ("outb %0, $0xf4" :: "a"((unsigned char)0x10));
}
