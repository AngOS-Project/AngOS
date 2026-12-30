CLANG ?= clang
LD := lld-link
BUILD ?= ../../build/uefi-ia32
OUT ?= ../../build/BOOTIA32.EFI
CFLAGS := --target=i686-pc-windows-msvc -m32 -mstackrealign -mno-sse -mno-mmx -ffreestanding -fshort-wchar -fno-stack-protector -fno-stack-check -fno-builtin -Wall -Wextra -Werror -I../../kernel/include

.PHONY: all clean

all: $(OUT)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/main.obj: src/main.c src/elf32.h src/handoff.h ../../kernel/include/tosaithe.h | $(BUILD)
	$(CLANG) $(CFLAGS) -c $< -o $@

$(OUT): $(BUILD)/main.obj
	mkdir -p $(dir $@)
	$(LD) /machine:x86 /subsystem:efi_application /entry:EfiMain /nodefaultlib /base:0 /fixed:no /out:$@ $^

clean:
	rm -rf $(BUILD) $(OUT)
