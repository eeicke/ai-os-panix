EFI_LIB ?= /usr/lib
OVMF_DIR ?= /usr/share/OVMF
IMAGE := build/panix.img

.PHONY: build run
.DELETE_ON_ERROR:

build: $(IMAGE)

run_qemu = qemu-system-x86_64 -drive if=pflash,format=raw,readonly=on,file=$(OVMF_DIR)/OVMF_CODE_4M.fd \
	    -drive if=pflash,format=raw,snapshot=on,file=$(OVMF_DIR)/OVMF_VARS_4M.fd \
	    -nographic -drive format=raw,snapshot=on,file=$(1)

run: build
	$(call run_qemu,$(IMAGE))

build/main.o: bootloader/main.c include/bootinfo.h Makefile
	mkdir -p build
	gcc -Iinclude -I/usr/include/efi -I/usr/include/efi/x86_64 -DGNU_EFI_USE_MS_ABI \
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
KERNEL_FLAGS := -Iinclude -Ikernel -ffreestanding -fno-pie -mno-red-zone \
                -fno-stack-protector -fno-asynchronous-unwind-tables -Wall -Wextra

build/kernel.elf: kernel/main.c
build/test-vmm.elf: tests/vmm.c
build/kernel.elf build/test-vmm.elf: $(ARCH_DIR)/entry.S $(ARCH_DIR)/serial.c \
                  kernel/pmm.c kernel/pmm.h kernel/log.c kernel/log.h \
                  kernel/panic.c kernel/panic.h \
                  kernel/vmm.h $(ARCH_DIR)/vmm.c \
                  $(ARCH_DIR)/tables.c $(ARCH_DIR)/interrupts.S \
                  kernel/platform.h include/bootinfo.h $(ARCH_DIR)/linker.ld Makefile
	mkdir -p build
	gcc $(KERNEL_FLAGS) -nostdlib -no-pie -Wl,--build-id=none \
	    -T $(ARCH_DIR)/linker.ld $(filter %.c %.S,$^) -o $@

.PHONY: test
test:
	mkdir -p build
	gcc -Iinclude -Ikernel -Wall -Wextra tests/pmm.c kernel/pmm.c -o build/test-pmm
	./build/test-pmm
	gcc -Ikernel -Wall -Wextra tests/log.c kernel/log.c -o build/test-log
	./build/test-log

.PHONY: test-vmm
test-vmm: $(IMAGE) build/test-vmm.elf
	cp $(IMAGE) build/test-vmm.img
	mcopy -o -i build/test-vmm.img build/test-vmm.elf ::/kernel.elf
	timeout 20 $(call run_qemu,build/test-vmm.img) -device isa-debug-exit,iobase=0xf4,iosize=1; test $$? -eq 33
