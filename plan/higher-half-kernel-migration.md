# Panix Higher-Half Kernel Migration Plan

Implemented for x86_64. The original proposal follows. See the README for
the current layout. The loader maps ELF segments and borrows firmware
subtrees until the existing VMM installs its own root. The linker leaves
the guard outside all loadable segments. The existing RIP-relative entry
switches to the high stack without a separate trampoline.

## 1. Objective

Move Panix to a higher-half kernel architecture while preserving the existing UEFI bootloader, dedicated kernel stack, serial output and architecture portability goals.

The kernel will continue to load into physical memory at 32 MiB but execute at a higher-half virtual address.

## 2. Proposed memory layout

| Region | Virtual address | Purpose |
|---|---|---|
| User space | `0x0000000000000000` | Future user processes |
| Higher-half direct map | `0xFFFF800000000000` | Future physical memory access |
| Kernel heap | `0xFFFFC00000000000` | Future dynamic allocations |
| MMIO | `0xFFFFE00000000000` | Future hardware mappings |
| Kernel image | `0xFFFFFFFF80000000` | Kernel executable and data |

These are proposed starting addresses. Only the mappings required for boot will be implemented initially.

### Kernel placement

| Property | Value |
|---|---|
| Physical base | `0x0000000002000000` |
| Virtual base | `0xFFFFFFFF80000000` |
| Page size | 4 KiB |
| Paging levels | 4 |
| Stack size | 16 KiB |
| Stack alignment | 16 bytes |
| Stack guard page | 4 KiB |

## 3. Implementation phases

### Phase 1 — Define the memory layout

Create architecture-specific constants for the kernel memory layout.

**New file**
- `src/kernel/arch/x86_64/memory.h`

Define the physical base, virtual base, page size and address conversion helpers for the kernel image.

Keep architecture-specific details isolated from the portable kernel core.

### Phase 2 — Update the linker script

**Modify** `src/kernel/arch/x86_64/linker.ld`

Separate the virtual memory address (VMA) from the load memory address (LMA) using linker `AT()` directives.

Organize the kernel into page-aligned sections with distinct permissions.

| Section | Read | Write | Execute |
|---|:---:|:---:|:---:|
| `.text` | Yes | No | Yes |
| `.rodata` | Yes | No | No |
| `.data` | Yes | Yes | No |
| `.bss` | Yes | Yes | No |
| Stack | Yes | Yes | No |
| Guard page | No | No | No |

Export linker symbols identifying the kernel boundaries and individual sections.

**Modify** `src/Makefile`

Add the x86-64 compiler flag:

```makefile
-mcmodel=kernel
```

Retain the existing `-ffreestanding`, `-fno-pie` and `-mno-red-zone` flags.

### Phase 3 — Update the ELF loader

**Modify** `src/bootloader/main.c`

The current bootloader rejects ELF segments whose physical and virtual addresses differ.

Update it to:

- Allocate memory using `p_paddr`.
- Load segment contents into physical memory.
- Zero uninitialized memory.
- Record the required virtual mappings using `p_vaddr`.
- Validate segment alignment, boundaries, overlaps and permissions.
- Validate the entry point against executable virtual segments.

The bootloader will continue using the ELF program headers as the source of mapping information.

### Phase 4 — Implement bootstrap paging

**New files**

- `src/bootloader/arch/x86_64/paging.c`
- `src/bootloader/arch/x86_64/paging.h`

Implement a minimal four-level x86-64 page table builder.

```text
PML4
  └── PDPT
       └── Page Directory
            └── Page Table
                 └── Physical Page
```

The bootloader will allocate page tables using UEFI `AllocatePages()`.

Create the following mappings.

| Mapping | Lifetime |
|---|---|
| Boot transition code | Temporary |
| Boot transition stack | Temporary |
| Kernel executable | Permanent |
| Kernel read-only data | Permanent |
| Kernel writable data | Permanent |
| Kernel stack | Permanent |
| Boot information and memory map | Until consumed |
| Page table access | Until replaced or adopted |

Enable supervisor-only mappings, write protection and non-executable data pages where supported.

Avoid identity mapping all physical memory unnecessarily.

### Phase 5 — Update the boot information structure

**Modify** `src/include/bootinfo.h`

Extend the boot information passed to the kernel to describe:

- Kernel physical base.
- Kernel virtual base.
- Kernel image size.
- Bootstrap paging structures and their reserved memory.
- Existing UEFI memory map information.

Ensure the boot information and memory map remain accessible after switching address spaces.

Preserve the project's architecture portability goals by keeping x86-specific paging details behind architecture-specific interfaces.

### Phase 6 — Implement the paging transition

**New file**

- `src/bootloader/arch/x86_64/handoff.S`

Implement a small assembly routine responsible for switching from the firmware's address space to Panix's address space.

The boot sequence will become:

```text
UEFI Firmware
      │
      ▼
Panix Bootloader
      │
      ├── Load kernel ELF
      ├── Allocate page tables
      ├── Establish virtual mappings
      ├── Prepare boot information
      ├── Retrieve final memory map
      └── ExitBootServices()
      │
      ▼
Assembly handoff
      │
      ├── Disable interrupts
      ├── Install new page tables (CR3)
      ├── Set boot information argument
      └── Jump to higher-half entry point
      │
      ▼
Kernel _start
      │
      ├── Initialize higher-half stack
      ├── Clear frame pointer
      └── Call kernel_main()
```

All required allocations will occur before the final UEFI memory map retrieval.

### Phase 7 — Update kernel entry and stack

**Modify** `src/kernel/arch/x86_64/entry.S`

Preserve the existing dedicated 16 KiB stack and add a guard page immediately beneath it.

```text
Higher addresses
┌──────────────────────┐
│ Stack top            │ ← RSP
├──────────────────────┤
│                      │
│ Kernel stack         │
│ 16 KiB               │
│          ↓           │
├──────────────────────┤
│ Guard page (4 KiB)   │ Unmapped
├──────────────────────┤
│ Kernel data          │
└──────────────────────┘
Lower addresses
```

The existing RIP-relative stack initialization should work naturally once linked and mapped into the higher half.

### Phase 8 — Remove temporary identity mappings

**New files**

- `src/kernel/arch/x86_64/paging.c`
- `src/kernel/arch/x86_64/paging.h`

Once the kernel is executing entirely in the higher half:

- Adopt the bootstrap page tables.
- Verify all required boot information is accessible.
- Remove temporary lower-half mappings.
- Flush stale TLB entries.
- Leave the null page unmapped.
- Preserve memory occupied by active paging structures.

This establishes a clean lower address space for future user processes.

## 4. Testing and verification

I would verify each stage using QEMU, OVMF, ELF inspection and GDB.

| Test | Expected result |
|---|---|
| Kernel compilation | No warnings or errors |
| ELF physical base | `0x02000000` |
| ELF virtual base | `0xFFFFFFFF80000000` |
| UEFI kernel loading | Successful |
| Page table installation | Successful |
| Instruction pointer | Higher-half address |
| Stack pointer | Higher-half address |
| Stack alignment | System V ABI compliant |
| Boot information | Accessible and intact |
| Kernel section permissions | Correct |
| Guard page | Unmapped |
| Temporary identity mappings | Removed |
| Existing serial output | Preserved |
| Reboot or triple fault | None |

Temporary diagnostic output could look like this:

```text
Panix Bootloader
Loading kernel... OK
Building page tables... OK
Exiting boot services... OK

Panix Kernel
Higher-half execution... OK
Kernel stack... OK
Boot information... OK
Identity mappings removed... OK

Hello World from Panix
```

## 5. Proposed file changes

```text
src/
├── Makefile                         [Modified]
├── bootloader/
│   ├── main.c                       [Modified]
│   └── arch/
│       └── x86_64/
│           ├── paging.c             [New]
│           ├── paging.h             [New]
│           └── handoff.S            [New]
├── include/
│   └── bootinfo.h                   [Modified]
└── kernel/
    └── arch/
        └── x86_64/
            ├── entry.S              [Modified]
            ├── linker.ld            [Modified]
            ├── memory.h             [New]
            ├── paging.c             [New]
            └── paging.h             [New]
```

## 6. Scope boundaries

I recommend keeping this migration focused. The following features can be implemented separately afterward:

- Physical memory allocator (PMM).
- Full virtual memory manager (VMM).
- Higher-half direct physical memory mapping.
- Kernel heap.
- Per-process address spaces.
- Kernel address space layout randomization (KASLR).
- Large page optimizations.
- Per-CPU kernel stacks.

## 7. Recommended implementation order

I would split the work into four independently verifiable milestones.

| Milestone | Deliverable |
|---|---|
| 1 | ELF loader supports separate physical and virtual addresses while retaining existing boot behavior |
| 2 | Panix boots using its own page tables |
| 3 | Kernel executes in the higher half with a protected stack |
| 4 | Temporary mappings removed, permissions hardened and migration documented |

**The main design decision is to have the bootloader establish the higher-half mapping before entering the kernel.** This keeps the kernel linked at its intended virtual address from the beginning and avoids introducing a separate low-address kernel bootstrap stage.

No source files have been changed yet.
