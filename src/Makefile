EFI_LIB ?= /usr/lib
OVMF_DIR ?= /usr/share/OVMF
IMAGE := build/panix.img

.PHONY: build run
.DELETE_ON_ERROR:

build: $(IMAGE)

run_qemu = qemu-system-x86_64 -drive if=pflash,format=raw,readonly=on,file=$(OVMF_DIR)/OVMF_CODE_4M.fd \
	    -drive if=pflash,format=raw,snapshot=on,file=$(OVMF_DIR)/OVMF_VARS_4M.fd \
	    -drive format=raw,snapshot=on,file=$(1)

run: build
	$(call run_qemu,$(IMAGE)) -nographic

build/main.o: bootloader/main.c include/bootinfo.h kernel/arch/x86_64/direct.h Makefile
	mkdir -p build
	gcc -Ikernel/arch/x86_64 -Iinclude -I/usr/include/efi -I/usr/include/efi/x86_64 -DGNU_EFI_USE_MS_ABI \
	    -ffreestanding -fpic -fshort-wchar -mno-red-zone -fno-stack-protector \
	    -Wall -Wextra -c $< -o $@

build/boot.so: build/main.o
	ld -nostdlib -shared -Bsymbolic -znocombreloc -T $(EFI_LIB)/elf_x86_64_efi.lds \
	    $(EFI_LIB)/crt0-efi-x86_64.o $< -L$(EFI_LIB) -z defs -lefi -lgnuefi -o $@

build/BOOTX64.EFI: build/boot.so
	objcopy -j .text -j .rodata -j .sdata -j .data -j .dynamic -j .dynsym \
	        -j .rel -j .rela -j .reloc --target=efi-app-x86_64 $< $@

$(IMAGE): build/BOOTX64.EFI build/kernel.elf
	mformat -i $@ -C -T 32768 ::
	mmd -i $@ ::/EFI ::/EFI/BOOT
	mcopy -i $@ $< ::/EFI/BOOT/BOOTX64.EFI
	mcopy -i $@ build/kernel.elf ::/kernel.elf

ARCH_DIR := kernel/arch/x86_64
KERNEL_FLAGS := -mcmodel=kernel -I$(ARCH_DIR) -Iinclude -Ikernel -ffreestanding -fno-pie -mno-red-zone -mgeneral-regs-only \
                -fno-stack-protector -fno-asynchronous-unwind-tables -Wall -Wextra

build/kernel.elf: kernel/main.c
build/test-vmm.elf: tests/vmm.c
build/test-timer.elf: tests/timer.c
build/test-irq.elf: tests/irq.c
build/test-scheduler.elf: tests/scheduler.c tests/registers.S
FAULT_KERNELS := $(addprefix build/fault-,de.elf ud.elf gp.elf pf.elf)
$(FAULT_KERNELS): tests/exceptions.c
$(FAULT_KERNELS): KERNEL_FLAGS += -DFAULT_$(patsubst fault-%,%,$(basename $(notdir $@)))
build/kernel.elf build/test-vmm.elf build/test-timer.elf build/test-irq.elf build/test-scheduler.elf $(FAULT_KERNELS): $(ARCH_DIR)/entry.S $(ARCH_DIR)/serial.c \
                  kernel/console.c kernel/console.h kernel/font.h \
                  kernel/pmm.c kernel/pmm.h kernel/log.c kernel/log.h \
                  kernel/keyboard.h $(ARCH_DIR)/keyboard.c \
                  kernel/irq.h $(ARCH_DIR)/irq.c $(ARCH_DIR)/io.h \
                  $(ARCH_DIR)/pic.c $(ARCH_DIR)/pic.h \
                  kernel/scheduler.c kernel/scheduler.h kernel/preempt.h kernel/context.h $(ARCH_DIR)/context.S \
                  kernel/timer.h $(ARCH_DIR)/pit.c \
                  kernel/panic.c kernel/panic.h \
                  kernel/vmm.h $(ARCH_DIR)/vmm.c \
                  $(ARCH_DIR)/tables.c $(ARCH_DIR)/exceptions.c $(ARCH_DIR)/interrupts.S \
                  kernel/platform.h $(ARCH_DIR)/direct.h include/bootinfo.h $(ARCH_DIR)/linker.ld Makefile
	mkdir -p build
	gcc $(KERNEL_FLAGS) -nostdlib -no-pie -Wl,--build-id=none \
	    -T $(ARCH_DIR)/linker.ld $(filter %.c %.S,$^) -o $@

.PHONY: test
test:
	mkdir -p build
	gcc -Itests/host -Iinclude -Ikernel -Wall -Wextra tests/pmm.c kernel/pmm.c -o build/test-pmm
	./build/test-pmm
	gcc -Itests/host -Iinclude -Ikernel -Wall -Wextra tests/log.c kernel/log.c kernel/console.c -o build/test-log
	./build/test-log
	gcc -Itests/host -Iinclude -Ikernel -Wall -Wextra tests/console.c kernel/console.c -o build/test-console
	./build/test-console

# Keep terminal input and Ctrl+C with the test runner.
test_qemu = $(call run_qemu,$(1)) -display none -monitor none -serial stdio

.PHONY: test-vmm test-timer test-irq test-scheduler
test-vmm test-timer test-irq test-scheduler: test-%: $(IMAGE) build/test-%.elf
	cp $(IMAGE) build/$@.img
	mcopy -o -i build/$@.img build/$@.elf ::/kernel.elf
	@echo "Booting $* tests in QEMU (20s timeout, Ctrl+C to stop)..."
	timeout --foreground 20 $(call test_qemu,build/$@.img) -device isa-debug-exit,iobase=0xf4,iosize=1 </dev/null; \
	case $$? in \
	    33) ;; \
	    124) echo "$* tests timed out after 20s" >&2; exit 1 ;; \
	    *) echo "$* tests failed (exit $$?)" >&2; exit 1 ;; \
	esac

.PHONY: test-exceptions
test-exceptions: $(FAULT_KERNELS:.elf=.check)

build/fault-%.check: build/fault-%.elf $(IMAGE)
	cp $(IMAGE) build/fault-$*.img
	mcopy -o -i build/fault-$*.img $< ::/kernel.elf
	@echo "Booting $* exception test in QEMU (20s timeout, Ctrl+C to stop)..."
	python3 tests/check_exception.py $* $(call test_qemu,build/fault-$*.img) </dev/null

.PHONY: test-keyboard
test-keyboard: $(IMAGE)
	@echo "Booting keyboard tests in QEMU (20s timeout, Ctrl+C to stop)..."
	python3 tests/keyboard.py $(call run_qemu,$(IMAGE))

.PHONY: run-gui
run-gui: build
	$(call run_qemu,$(IMAGE)) -serial stdio
