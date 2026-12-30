ENTRY(stage2_start)

SECTIONS
{
    . = 0x8000;
    .text : {
        *(.text16)
        *(.text32)
        *(.text64)
        *(.text .text.*)
    }
    .rodata : { *(.rodata .rodata.*) }
    .data : { *(.data .data.*) }
    __bss_start = .;
    .bss (NOLOAD) : {
        *(COMMON)
        *(.bss .bss.*)
    }
    __bss_end = .;

    ASSERT(__bss_end <= 0xA000, "BIOS stage two exceeds its reserved 8 KiB area")
}
