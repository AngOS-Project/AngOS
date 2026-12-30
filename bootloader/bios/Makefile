NASM ?= nasm
CC := clang
LD := ld.lld
BUILD ?= ../../build/bios

STAGE1 := $(BUILD)/stage1.bin
STAGE2 := $(BUILD)/stage2.bin
STAGE2_SMOKE := $(BUILD)/stage2-smoke.bin
STAGE2_OBJECT := $(BUILD)/stage2.o
STAGE2_SMOKE_OBJECT := $(BUILD)/stage2-smoke.o
LOADER_OBJECT := $(BUILD)/bios_loader.o

CFLAGS := --target=i386-unknown-elf -m32 -march=i386 -Os \
          -ffreestanding -fno-builtin -fno-stack-protector \
          -fno-pic -fno-pie -fno-asynchronous-unwind-tables \
          -fno-unwind-tables -mno-sse -mno-mmx -msoft-float \
          -Wall -Wextra -Werror

.PHONY: all clean stage2-smoke

all: $(STAGE1) $(STAGE2)

$(BUILD):
	mkdir -p $(BUILD)

$(STAGE1): stage1.asm | $(BUILD)
	$(NASM) -f bin $< -o $@

$(STAGE2_OBJECT): stage2.asm | $(BUILD)
	$(NASM) -f elf32 $< -o $@

$(STAGE2_SMOKE_OBJECT): stage2.asm | $(BUILD)
	$(NASM) -DBIOS_SMOKE_TEST=1 -f elf32 $< -o $@

$(LOADER_OBJECT): bios_loader.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(STAGE2): $(STAGE2_OBJECT) $(LOADER_OBJECT) stage2.ld
	$(LD) -m elf_i386 -T stage2.ld --oformat binary $(STAGE2_OBJECT) $(LOADER_OBJECT) -o $@
	python -c "from pathlib import Path; p=Path('$@'); d=p.read_bytes(); assert len(d) <= 8192, 'BIOS stage two exceeds 8192 bytes'; p.write_bytes(d.ljust(8192, b'\0'))"

$(STAGE2_SMOKE): $(STAGE2_SMOKE_OBJECT) $(LOADER_OBJECT) stage2.ld
	$(LD) -m elf_i386 -T stage2.ld --oformat binary $(STAGE2_SMOKE_OBJECT) $(LOADER_OBJECT) -o $@
	python -c "from pathlib import Path; p=Path('$@'); d=p.read_bytes(); assert len(d) <= 8192, 'BIOS smoke stage two exceeds 8192 bytes'; p.write_bytes(d.ljust(8192, b'\0'))"

stage2-smoke: $(STAGE2_SMOKE)

clean:
	rm -rf $(BUILD)
