OUTPUT_FORMAT(elf32-i386)
OUTPUT_ARCH(i386)
ENTRY(angos_x86_entry)

SECTIONS
{
    KERNEL_VIRTUAL_BASE = 0xC0000000;
    KERNEL_PHYSICAL_BASE = 0x00100000;

    . = KERNEL_VIRTUAL_BASE;

    .text ALIGN(0x1000) : AT(ADDR(.text) - KERNEL_VIRTUAL_BASE + KERNEL_PHYSICAL_BASE)
    {
        KEEP(*(.tsbp))
        *(.text.entry)
        *(.text .text.*)
    }

    .rodata ALIGN(0x1000) : AT(ADDR(.rodata) - KERNEL_VIRTUAL_BASE + KERNEL_PHYSICAL_BASE)
    {
        *(.rodata .rodata.*)
    }

    .data ALIGN(0x1000) : AT(ADDR(.data) - KERNEL_VIRTUAL_BASE + KERNEL_PHYSICAL_BASE)
    {
        *(.data .data.*)
    }

    .bss ALIGN(0x1000) (NOLOAD) : AT(ADDR(.bss) - KERNEL_VIRTUAL_BASE + KERNEL_PHYSICAL_BASE)
    {
        *(COMMON)
        *(.bss .bss.*)
        . = ALIGN(16);
        angos_x86_stack_bottom = .;
        . += 0x10000;
        angos_x86_stack_top = .;
    }

    ASSERT((angos_x86_stack_top & 15) == 0, "x86 stack must be 16-byte aligned")
    ASSERT(angos_x86_stack_top <= 0xC4000000, "x86 kernel overlaps the physical direct-map window")
    ASSERT(angos_x86_stack_top <= 0xFFFFFFFF, "x86 stack exceeds 32-bit address space")

    /DISCARD/ :
    {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }
}
