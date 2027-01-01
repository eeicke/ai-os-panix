#include "bootinfo.h"
#include "log.h"
#include "platform.h"
#include "pmm.h"
#include "vmm.h"

#define CHECK(expr) do { if (!(expr)) { log_error(#expr); return; } } while (0)

void kernel_main(const struct boot_info *boot)
{
    platform_init();
    CHECK(pmm_init(boot));
    CHECK(vmm_init(boot));
    uint64_t a = page_alloc(), b = page_alloc();
    CHECK(a && b && a != b);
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
    CHECK(*(volatile uint64_t *)a == 42);
    uint64_t pa;
    unsigned flags;
    CHECK(vmm_lookup(va + 7, &pa, &flags) && pa == a + 7 && flags == VMM_WRITE);
    CHECK(vmm_protect(va, VMM_EXEC));
    CHECK(vmm_lookup(va, &pa, &flags) && pa == a && flags == VMM_EXEC);
    *(volatile uint64_t *)b = 99;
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
