OUTPUT_FORMAT(elf32-i386)
OUTPUT_ARCH(i386)
ENTRY(angos_x86_entry)

SECTIONS
{
    . = 0xC0000000;

    .text ALIGN(0x1000) :
    {
        KEEP(*(.tsbp))
        *(.text.entry)
        *(.text .text.*)
    }

    .rodata ALIGN(0x1000) :
    {
        *(.rodata .rodata.*)
    }

    .data ALIGN(0x1000) :
    {
        *(.data .data.*)
    }

    .bss ALIGN(0x1000) :
    {
        *(COMMON)
        *(.bss .bss.*)
        . = ALIGN(16);
        angos_x86_stack_bottom = .;
        . += 0x10000;
        angos_x86_stack_top = .;
    }

    ASSERT((angos_x86_stack_top & 15) == 0, "x86 stack must be 16-byte aligned")
    ASSERT(angos_x86_stack_top <= 0xFFFFFFFF, "x86 stack exceeds 32-bit address space")

    /DISCARD/ :
    {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }
}
