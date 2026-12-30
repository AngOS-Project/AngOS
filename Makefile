CC := clang
AS := clang
LD := ld.lld

.DEFAULT_GOAL := all

ARCH ?= x86-64

ifeq ($(ARCH),x86-64)
TARGET := x86_64-unknown-elf
ARCH_C := kernel/arch/x86/common/io.c kernel/arch/x86/common/pic.c kernel/arch/x86/common/irq.c kernel/arch/x86-64/interrupts.c kernel/arch/x86-64/context.c kernel/arch/x86-64/paging.c kernel/arch/x86-64/pit.c
ARCH_ASM := kernel/arch/x86-64/context.asm kernel/arch/x86-64/paging.asm
else ifeq ($(ARCH),ia32)
else ifeq ($(ARCH),x86)
$(error Use ARCH=ia32 for the 32-bit kernel target)
else
$(error Unsupported ARCH '$(ARCH)'; available architecture targets: x86-64, ia32)
endif

BUILD := build

ifeq ($(ARCH),x86-64)
CFLAGS := --target=$(TARGET) -m64 -mcmodel=kernel -mno-red-zone \
          -ffreestanding -fno-stack-protector -mgeneral-regs-only \
          -fno-asynchronous-unwind-tables -fno-unwind-tables \
          -Wall -Wextra \
          -Ikernel/include \
          -Ikernel/x86-64
ASFLAGS := --target=$(TARGET) -m64
KERNEL := $(BUILD)/AngOS.elf
UEFI := $(BUILD)/AngOS.efi
else ifeq ($(ARCH),ia32)
KERNEL := $(BUILD)/AngOS-IA32.elf
UEFI := $(BUILD)/BOOTIA32.EFI
endif

IA32_CFLAGS := --target=i386-unknown-elf -m32 -DANGOS_PHYS_MEMORY_ONLY -ffreestanding -fno-stack-protector -mgeneral-regs-only -fno-asynchronous-unwind-tables -fno-unwind-tables -Wall -Wextra -Ikernel/include -Ikernel/memory
IA32_KERNEL_C := \
    kernel/arch/x86/interrupts.c \
    kernel/arch/x86/gdt.c \
    kernel/arch/x86/idt.c \
    kernel/arch/x86/init.c \
    kernel/arch/x86/entry.c \
    kernel/arch/x86/diagnostics.c \
    kernel/arch/x86/pit.c \
    kernel/arch/x86/paging.c \
    kernel/arch/x86/context.c \
    kernel/arch/x86/common/io.c \
    kernel/arch/x86/common/pic.c \
    kernel/arch/x86/common/irq.c \
    kernel/time/timer.c \
    kernel/memory/memory.c \
    kernel/libc/mem.c
IA32_KERNEL_ASM := \
    kernel/arch/x86/boot.asm \
    kernel/arch/x86/gdt.asm \
    kernel/arch/x86/context.asm \
    kernel/arch/x86/paging.asm
IA32_KERNEL_OBJS := $(patsubst kernel/%.c,$(BUILD)/ia32/%.o,$(IA32_KERNEL_C)) \
    $(patsubst kernel/%.asm,$(BUILD)/ia32/%_asm.o,$(IA32_KERNEL_ASM))

.PHONY: ia32-kernel ia32-uefi-loader test-ia32-elf ia32-uefi-smoke x86-64-uefi-smoke

ia32-uefi-smoke: ia32-kernel ia32-uefi-loader
	sh tools/ia32-uefi-smoke.sh

x86-64-uefi-smoke: kernel uefi
	sh tools/x86-64-uefi-smoke.sh

test-ia32-elf:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -Ibootloader/uefi-ia32/src tools/ia32-elf-tests/elf32_test.c -o $(BUILD)/ia32_elf_test
	$(BUILD)/ia32_elf_test


ia32-uefi-loader:
	$(MAKE) -C bootloader/uefi-ia32

ia32-kernel: $(BUILD)/AngOS-IA32.elf

$(BUILD)/AngOS-IA32.elf: $(IA32_KERNEL_OBJS) kernel/arch/x86/kernel.ld
	$(LD) -m elf_i386 -nostdlib -T kernel/arch/x86/kernel.ld $(IA32_KERNEL_OBJS) -o $@
	@echo "32-bit x86 kernel linked: $@"

$(BUILD)/ia32/%.o: kernel/%.c
	@mkdir -p $(dir $@)
	$(CC) $(IA32_CFLAGS) -c $< -o $@

$(BUILD)/ia32/%_asm.o: kernel/%.asm
	@mkdir -p $(dir $@)
	nasm -f elf32 $< -o $@

KERNEL_C := \
    $(ARCH_C) \
    kernel/time/timer.c \
    kernel/x86-64/init.c \
    kernel/x86-64/diagnostics.c \
    kernel/x86-64/entry.c \
    kernel/x86-64/power.c \
    kernel/arch/x86-64/gdt.c \
    kernel/arch/x86-64/idt.c \
    kernel/x86-64/syscall/syscall.c \
    kernel/x86-64/syscall/debug_log.c \
    kernel/x86-64/drivers/keyboard.c \
    kernel/memory/memory.c \
    kernel/term/terminal.c \
    kernel/libc/kernel.c \
    kernel/libc/mem.c \
    kernel/disk/PIO.c \
    kernel/disk/block.c \
    kernel/disk/Volume.c \
    kernel/fs/FATCore.c \
    kernel/fs/FATNode.c \
    kernel/fs/FATWrite.c \
    kernel/fs/FATCheck.c \
    kernel/fs/FATFormat.c \
    kernel/fs/FAT.c \
    kernel/fs/FS.c \
    kernel/fs/VFS.c \
    kernel/fs/VFSFAT.c \
    kernel/process/scheduler_core.c \
    kernel/process/task.c \
    kernel/process/elf64.c \
    kernel/process/process.c

KERNEL_ASM := \
    kernel/x86-64/entry.s \
    kernel/arch/x86-64/gdt.S \
    $(ARCH_ASM)

KERNEL_C_OBJS := $(KERNEL_C:kernel/%.c=$(BUILD)/%.o)

KERNEL_ASM_OBJS := \
    $(patsubst kernel/%.s,$(BUILD)/%_asm.o,$(filter %.s,$(KERNEL_ASM))) \
    $(patsubst kernel/%.S,$(BUILD)/%_asm.o,$(filter %.S,$(KERNEL_ASM))) \
    $(patsubst kernel/%.asm,$(BUILD)/%_asm.o,$(filter %.asm,$(KERNEL_ASM)))

KERNEL_OBJS := $(KERNEL_C_OBJS) $(KERNEL_ASM_OBJS)

ARCH_CHECK_CFLAGS := -ffreestanding -fno-stack-protector -mgeneral-regs-only -Wall -Wextra -Werror -Ikernel/include -Ikernel/x86-64

arch-check: arch-x86-check arch-x86-64-check

arch-x86-check:
	@mkdir -p $(BUILD)/arch-check/x86
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/interrupts.c -o $(BUILD)/arch-check/x86/interrupts.o
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/gdt.c -o $(BUILD)/arch-check/x86/gdt.o
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/idt.c -o $(BUILD)/arch-check/x86/idt.o
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/init.c -o $(BUILD)/arch-check/x86/init.o
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/entry.c -o $(BUILD)/arch-check/x86/entry.o
	nasm -f elf32 kernel/arch/x86/boot.asm -o $(BUILD)/arch-check/x86/boot_asm.o
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/pit.c -o $(BUILD)/arch-check/x86/pit.o
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/common/io.c -o $(BUILD)/arch-check/x86/io.o
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/common/pic.c -o $(BUILD)/arch-check/x86/pic.o
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/common/irq.c -o $(BUILD)/arch-check/x86/irq.o
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/context.c -o $(BUILD)/arch-check/x86/context.o
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/time/timer.c -o $(BUILD)/arch-check/x86/timer.o
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/paging.c -o $(BUILD)/arch-check/x86/paging.o
	$(CC) --target=i386-unknown-elf -m32 $(ARCH_CHECK_CFLAGS) -c kernel/memory/memory.c -o $(BUILD)/arch-check/x86/memory.o
	nasm -f elf32 kernel/arch/x86/gdt.asm -o $(BUILD)/arch-check/x86/gdt_asm.o
	nasm -f elf32 kernel/arch/x86/context.asm -o $(BUILD)/arch-check/x86/context_asm.o
	nasm -f elf32 kernel/arch/x86/paging.asm -o $(BUILD)/arch-check/x86/paging_asm.o

arch-x86-64-check:
	@mkdir -p $(BUILD)/arch-check/x86-64
	$(CC) --target=x86_64-unknown-elf -m64 -mcmodel=kernel -mno-red-zone -mgeneral-regs-only $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/common/io.c -o $(BUILD)/arch-check/x86-64/io.o
	$(CC) --target=x86_64-unknown-elf -m64 -mcmodel=kernel -mno-red-zone -mgeneral-regs-only $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/common/pic.c -o $(BUILD)/arch-check/x86-64/pic.o
	$(CC) --target=x86_64-unknown-elf -m64 -mcmodel=kernel -mno-red-zone -mgeneral-regs-only $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86/common/irq.c -o $(BUILD)/arch-check/x86-64/irq.o
	$(CC) --target=x86_64-unknown-elf -m64 -mcmodel=kernel -mno-red-zone -mgeneral-regs-only $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86-64/interrupts.c -o $(BUILD)/arch-check/x86-64/interrupts.o
	$(CC) --target=x86_64-unknown-elf -m64 -mcmodel=kernel -mno-red-zone -mgeneral-regs-only $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86-64/context.c -o $(BUILD)/arch-check/x86-64/context.o
	$(CC) --target=x86_64-unknown-elf -m64 -mcmodel=kernel -mno-red-zone -mgeneral-regs-only $(ARCH_CHECK_CFLAGS) -c kernel/time/timer.c -o $(BUILD)/arch-check/x86-64/timer.o
	$(CC) --target=x86_64-unknown-elf -m64 -mcmodel=kernel -mno-red-zone -mgeneral-regs-only $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86-64/pit.c -o $(BUILD)/arch-check/x86-64/pit.o
	$(CC) --target=x86_64-unknown-elf -m64 -mcmodel=kernel -mno-red-zone -mgeneral-regs-only $(ARCH_CHECK_CFLAGS) -c kernel/arch/x86-64/paging.c -o $(BUILD)/arch-check/x86-64/paging.o
	nasm -f elf64 kernel/arch/x86-64/context.asm -o $(BUILD)/arch-check/x86-64/context_asm.o
	nasm -f elf64 kernel/arch/x86-64/paging.asm -o $(BUILD)/arch-check/x86-64/paging_asm.o


.PHONY: all kernel uefi clean deploy run run-fat32 run-fat16 arch-check arch-x86-check arch-x86-64-check test-block test-vfs test-volume test-syscall test-fat-core test-fat-node test-fs-api test-fat-write test-fat-phase2 test-memory test-heap test-scheduler test-timer test-irq test-pic test-task test-elf64 test-process

all: kernel uefi

kernel: $(KERNEL)

uefi: $(UEFI)

ifeq ($(ARCH),x86-64)
$(KERNEL): $(KERNEL_OBJS) kernel/linker.ld
	@mkdir -p $(dir $@)
	$(LD) -m elf_x86_64 -nostdlib -T kernel/linker.ld $(KERNEL_OBJS) -o $@
	@echo "Kernel linked: $@"

endif

$(BUILD)/%.o: kernel/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%_asm.o: kernel/%.s
	@mkdir -p $(dir $@)
	$(AS) $(ASFLAGS) -c $< -o $@

$(BUILD)/%_asm.o: kernel/%.asm
	@mkdir -p $(dir $@)
	nasm -f elf64 $< -o $@

ifeq ($(ARCH),x86-64)
$(UEFI):
	$(MAKE) -C bootloader/uefi

else ifeq ($(ARCH),ia32)
$(UEFI): ia32-uefi-loader
endif

clean:
	rm -rf $(BUILD)
ifeq ($(ARCH),ia32)
	$(MAKE) -C bootloader/uefi-ia32 clean
else
	$(MAKE) -C bootloader/uefi clean
endif

deploy: all userspace
	cp build/AngOS.efi qemu/EFI/BOOT/BOOTX64.EFI
	cp build/AngOS.elf qemu/AngOS.elf

run: deploy
	@rm -rf build/qemu-fat-root
	@mkdir -p build/qemu-fat-root/EFI/BOOT
	cp build/AngOS.efi build/qemu-fat-root/EFI/BOOT/BOOTX64.EFI
	cp build/AngOS.elf build/qemu-fat-root/AngOS.elf
	@mkdir -p build/qemu-fat-root/APPS
	cp $(USER_DIR)/hello.elf build/qemu-fat-root/APPS/HELLO.ELF
	cp $(USER_DIR)/args.elf build/qemu-fat-root/APPS/ARGS.ELF
	cp $(USER_DIR)/exitcode.elf build/qemu-fat-root/APPS/EXITCODE.ELF
	cp $(USER_DIR)/input.elf build/qemu-fat-root/APPS/INPUT.ELF
	cp $(USER_DIR)/files.elf build/qemu-fat-root/APPS/FILES.ELF
	cp $(USER_DIR)/pkg.elf build/qemu-fat-root/APPS/PKG.ELF
	cp $(USER_DIR)/process.elf build/qemu-fat-root/APPS/PROCESS.ELF
	cp $(USER_DIR)/waitchild.elf build/qemu-fat-root/APPS/WAITCHILD.ELF
	cp userspace/packages/hello.pkg build/qemu-fat-root/APPS/HELLO.PKG
	/mingw64/bin/qemu-system-x86_64.exe \
		-serial file:angos-serial.log \
		-drive if=pflash,format=raw,readonly=on,file=/mingw64/share/qemu/edk2-x86_64-code.fd \
		-drive if=pflash,format=raw,file=qemu/UEFI_VARS.fd \
		-drive format=raw,file=fat:rw:build/qemu-fat-root \
		-m 512M \
		-no-reboot \
		-d int,cpu_reset \
		-D qemu/qemu.log

.PHONY: run-fat32
stage-apps: userspace
	@mkdir -p build/staged-apps
	cp $(USER_DIR)/hello.elf build/staged-apps/HELLO.ELF
	cp $(USER_DIR)/args.elf build/staged-apps/ARGS.ELF
	cp $(USER_DIR)/exitcode.elf build/staged-apps/EXITCODE.ELF
	cp $(USER_DIR)/input.elf build/staged-apps/INPUT.ELF
	cp $(USER_DIR)/files.elf build/staged-apps/FILES.ELF
	cp $(USER_DIR)/pkg.elf build/staged-apps/PKG.ELF
	cp $(USER_DIR)/process.elf build/staged-apps/PROCESS.ELF
	cp $(USER_DIR)/waitchild.elf build/staged-apps/WAITCHILD.ELF
	cp userspace/packages/hello.pkg build/staged-apps/HELLO.PKG

run-fat32: deploy stage-apps
	@mkdir -p build
	python tools/make_fat32_test_disk.py build/fat32-test-disk.img build/AngOS.efi build/AngOS.elf build/staged-apps
	cp qemu/UEFI_VARS.fd build/UEFI_VARS_FAT32.fd
	/mingw64/bin/qemu-system-x86_64.exe \
		-serial file:angos-fat32-serial.log \
		-drive if=pflash,format=raw,readonly=on,file=/mingw64/share/qemu/edk2-x86_64-code.fd \
		-drive if=pflash,format=raw,file=build/UEFI_VARS_FAT32.fd \
		-drive if=ide,index=0,media=disk,format=raw,file=build/fat32-test-disk.img \
		-boot order=c \
		-m 512M \
		-no-reboot \
		-d int,cpu_reset \
		-D qemu/qemu-fat32.log

.PHONY: run-fat16
run-fat16: deploy
	@mkdir -p build
	python tools/make_fat32_test_disk.py build/fat32-test-disk.img build/AngOS.efi build/AngOS.elf
	python tools/make_fat16_test_disk.py build/fat16-test-disk.img
	cp qemu/UEFI_VARS.fd build/UEFI_VARS_FAT16.fd
	/mingw64/bin/qemu-system-x86_64.exe \
		-serial file:angos-fat16-serial.log \
		-drive if=pflash,format=raw,readonly=on,file=/mingw64/share/qemu/edk2-x86_64-code.fd \
		-drive if=pflash,format=raw,file=build/UEFI_VARS_FAT16.fd \
		-drive if=ide,index=0,media=disk,format=raw,file=build/fat32-test-disk.img \
		-drive if=ide,index=1,media=disk,format=raw,file=build/fat16-test-disk.img \
		-boot order=c -m 512M -no-reboot -d int,cpu_reset -D qemu/qemu-fat16.log

test-fat-core:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -Itools/fat-native-tests/include -Ikernel/fs kernel/fs/FATCore.c tools/fat-native-tests/fat_native_core_test.c -o $(BUILD)/fat_native_core_test.exe
	$(BUILD)/fat_native_core_test.exe

test-fat-node:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -fno-builtin -Itools/fat-node-tests/include -Ikernel/fs kernel/fs/FATNode.c tools/fat-node-tests/fat_node_test.c -o $(BUILD)/fat_node_test.exe
	$(BUILD)/fat_node_test.exe

test-fs-api:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -fno-builtin -Itools/fat-node-tests/include -Ikernel/include -Ikernel/fs kernel/fs/FATNode.c kernel/fs/FATWrite.c kernel/fs/FS.c tools/fat-node-tests/fs_api_test.c -o $(BUILD)/fat_fs_api_test.exe
	$(BUILD)/fat_fs_api_test.exe

test-fat-write:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -fno-builtin -Itools/fat-write-tests/include -Ikernel/fs kernel/fs/FATNode.c kernel/fs/FATWrite.c tools/fat-write-tests/fat_write_test.c -o $(BUILD)/fat_write_test.exe
	$(BUILD)/fat_write_test.exe

.PHONY: test-ata-flush
test-ata-flush:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -fno-builtin -DANGOS_ATA_TEST -DANGOS_BLOCK_TEST -Itools/ata-tests/include -Ikernel/include -Ikernel/fs kernel/disk/PIO.c kernel/disk/block.c tools/ata-tests/ata_flush_test.c -o $(BUILD)/ata_flush_test.exe
	$(BUILD)/ata_flush_test.exe

test-fat-phase2:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -fno-builtin -Itools/fat-phase2-tests/include -Ikernel/include -Ikernel/fs kernel/fs/FATCore.c kernel/fs/FATNode.c kernel/fs/FATCheck.c kernel/fs/FATFormat.c tools/fat-phase2-tests/fat_phase2_test.c -o $(BUILD)/fat_phase2_test.exe
	$(BUILD)/fat_phase2_test.exe

test-memory:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -DANGOS_PHYS_MEMORY_ONLY -Ikernel/include -Ikernel/memory kernel/memory/memory.c tools/memory-tests/physical_memory_test.c -o $(BUILD)/physical_memory_test.exe
	$(BUILD)/physical_memory_test.exe

test-heap:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -fno-builtin -Ikernel/include -Ikernel/memory kernel/memory/memory.c tools/heap-tests/heap_test.c -o $(BUILD)/heap_test.exe
	$(BUILD)/heap_test.exe

test-scheduler:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -Ikernel/include -Ikernel/process kernel/process/scheduler_core.c tools/scheduler-tests/scheduler_core_test.c -o $(BUILD)/scheduler_core_test.exe
	$(BUILD)/scheduler_core_test.exe

test-timer:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -Ikernel/include kernel/time/timer.c tools/timer-tests/timer_test.c -o $(BUILD)/timer_test.exe
	$(BUILD)/timer_test.exe

test-irq:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -mgeneral-regs-only -Ikernel/include kernel/arch/x86/common/irq.c tools/irq-tests/irq_test.c -o $(BUILD)/irq_test.exe
	$(BUILD)/irq_test.exe

test-pic:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -mgeneral-regs-only -Ikernel/include kernel/arch/x86/common/pic.c tools/pic-tests/pic_test.c -o $(BUILD)/pic_test.exe
	$(BUILD)/pic_test.exe

test-task:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Ikernel/include -Ikernel/process -Ikernel/x86-64 kernel/process/task.c kernel/process/scheduler_core.c tools/task-tests/task_test.c -Wl,--gc-sections -o $(BUILD)/task_test.exe
	$(BUILD)/task_test.exe

test-elf64:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -Ikernel/include kernel/process/elf64.c tools/elf64-tests/elf64_test.c -o $(BUILD)/elf64_test.exe
	$(BUILD)/elf64_test.exe

test-process:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -ffunction-sections -fdata-sections -DANGOS_PROCESS_TEST -Ikernel/include -Ikernel/x86-64 kernel/process/process.c tools/process-tests/process_test.c -Wl,--gc-sections -o $(BUILD)/process_test.exe
	$(BUILD)/process_test.exe

.PHONY: test-vfs
test-vfs:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -DANGOS_VFS_TEST -Ikernel/include kernel/libc/mem.c kernel/fs/VFS.c tools/vfs-tests/vfs_test.c -o $(BUILD)/vfs_test.exe
	$(BUILD)/vfs_test.exe

.PHONY: test-block
test-block:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -DANGOS_BLOCK_TEST -Ikernel/include kernel/disk/block.c tools/block-tests/block_test.c -o $(BUILD)/block_test.exe
	$(BUILD)/block_test.exe

.PHONY: test-volume
test-volume:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -fno-builtin -Ikernel/include -Ikernel/fs kernel/disk/Volume.c tools/volume-tests/volume_test.c -o $(BUILD)/volume_test.exe
	$(BUILD)/volume_test.exe

.PHONY: test-syscall
test-syscall:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 -Wall -Wextra -Werror -Ikernel/include -Ikernel/x86-64 kernel/x86-64/syscall/syscall.c tools/syscall-tests/syscall_test.c -o $(BUILD)/syscall_test.exe
	$(BUILD)/syscall_test.exe

USER_CC := $(CC)
USER_LD := $(LD)
USER_DIR := $(BUILD)/userspace
USER_FLAGS := --target=$(TARGET) -m64 -mcmodel=large -mno-red-zone -ffreestanding -fno-stack-protector -fno-pie -fno-asynchronous-unwind-tables -fno-unwind-tables -Wall -Wextra -Werror -Iuserspace/include
USER_APPS := hello args exitcode input files pkg process waitchild
.PHONY: userspace userspace-clean
userspace: $(addprefix $(USER_DIR)/,$(addsuffix .elf,$(USER_APPS)))
userspace-clean:
	rm -rf $(USER_DIR)
$(USER_DIR)/startup.o: userspace/startup.S
	@mkdir -p $(dir $@)
	$(USER_CC) $(USER_FLAGS) -c $< -o $@
$(USER_DIR)/libc.o: userspace/libc.c userspace/include/angos.h
	@mkdir -p $(dir $@)
	$(USER_CC) $(USER_FLAGS) -c $< -o $@
$(USER_DIR)/%.o: userspace/apps/%.c userspace/include/angos.h
	@mkdir -p $(dir $@)
	$(USER_CC) $(USER_FLAGS) -c $< -o $@
$(USER_DIR)/%.elf: $(USER_DIR)/%.o $(USER_DIR)/startup.o $(USER_DIR)/libc.o userspace/linker.ld
	$(USER_LD) -m elf_x86_64 -nostdlib -static -z max-page-size=4096 -T userspace/linker.ld $(filter %.o,$^) -o $@

.PHONY: test-userspace
test-userspace: userspace
	python tools/test_userspace.py $(addprefix $(USER_DIR)/,$(addsuffix .elf,$(USER_APPS)))


.PHONY: bios-bootloader bios-image bios-smoke bios-kernel-smoke run-bios x86-16-bootloader x86-16-check

x86-16-bootloader: bios-bootloader

x86-16-check: x86-16-bootloader
	@test "$$(wc -c < $(BUILD)/bios/stage1.bin)" -eq 512
	@test "$$(wc -c < $(BUILD)/bios/stage2.bin)" -eq 8192
	@test "$$(od -An -tx1 -j510 -N2 $(BUILD)/bios/stage1.bin | tr -d ' \n')" = "55aa"
	@echo "x86-16 BIOS bootloader image checks passed"

bios-bootloader:
	$(MAKE) -C bootloader/bios BUILD=../../$(BUILD)/bios

bios-image: bios-bootloader kernel
	python tools/make_bios_test_disk.py $(BUILD)/bios/stage1.bin $(BUILD)/bios/stage2.bin $(BUILD)/AngOS-bios.img $(KERNEL)
	@echo "BIOS kernel test disk created: $(BUILD)/AngOS-bios.img"

bios-kernel-smoke: bios-image
	sh tools/bios-kernel-smoke.sh $(BUILD)/AngOS-bios.img

bios-smoke: x86-16-check
	$(MAKE) -C bootloader/bios BUILD=../../$(BUILD)/bios stage2-smoke
	python tools/make_bios_test_disk.py $(BUILD)/bios/stage1.bin $(BUILD)/bios/stage2-smoke.bin $(BUILD)/AngOS-bios-smoke.img
	sh tools/bios-smoke.sh $(BUILD)/AngOS-bios-smoke.img

run-bios: bios-image
	/mingw64/bin/qemu-system-x86_64.exe \
		-drive format=raw,file=$(BUILD)/AngOS-bios.img \
		-boot order=c \
		-m 512M \
		-serial file:angos-bios-serial.log \
		-no-reboot \
		-d int,cpu_reset \
		-D qemu/qemu-bios.log
