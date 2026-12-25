NASM ?= nasm
BUILD ?= ../../build/bios

STAGE1 := $(BUILD)/stage1.bin
STAGE2 := $(BUILD)/stage2.bin

.PHONY: all clean

all: $(STAGE1) $(STAGE2)

$(BUILD):
	mkdir -p $(BUILD)

$(STAGE1): stage1.asm | $(BUILD)
	$(NASM) -f bin $< -o $@

$(STAGE2): stage2.asm | $(BUILD)
	$(NASM) -f bin $< -o $@

clean:
	rm -rf $(BUILD)
