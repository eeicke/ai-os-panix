#include "bootinfo.h"
#include "panic.h"
#include "platform.h"
#include "pmm.h"
#include "vmm.h"

void kernel_main(const struct boot_info *boot)
{
    platform_init();
    KASSERT(pmm_init(boot));
    KASSERT(vmm_init(boot));

    // Use actual faulting instructions so the CPU supplies the error code.
#if defined(FAULT_de)
    __asm__ volatile ("divq %%rcx" :: "a"(1ul), "d"(0ul), "c"(0ul) : "cc");
#elif defined(FAULT_ud)
    __asm__ volatile ("ud2");
#elif defined(FAULT_gp)
    __asm__ volatile ("mov %%ax, %%ds" :: "a"(0x18));
#elif defined(FAULT_pf)
    *(volatile uint64_t *)VMM_BASE = 1;
#else
#error Missing fault selection
#endif
    panic("Expected CPU exception");
}
