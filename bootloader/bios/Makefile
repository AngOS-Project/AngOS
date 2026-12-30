NASM ?= nasm
BUILD ?= ../../build/bios

STAGE1 := $(BUILD)/stage1.bin
STAGE2 := $(BUILD)/stage2.bin
STAGE2_SMOKE := $(BUILD)/stage2-smoke.bin

.PHONY: all clean stage2-smoke

all: $(STAGE1) $(STAGE2)

$(BUILD):
	mkdir -p $(BUILD)

$(STAGE1): stage1.asm | $(BUILD)
	$(NASM) -f bin $< -o $@

$(STAGE2): stage2.asm | $(BUILD)
	$(NASM) -f bin $< -o $@

$(STAGE2_SMOKE): stage2.asm | $(BUILD)
	$(NASM) -DBIOS_SMOKE_TEST=1 -f bin $< -o $@

stage2-smoke: $(STAGE2_SMOKE)

clean:
	rm -rf $(BUILD)
