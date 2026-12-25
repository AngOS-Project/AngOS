OUTPUT_FORMAT(elf64-x86-64)
ENTRY(_start)
PHDRS { text PT_LOAD FLAGS(5); data PT_LOAD FLAGS(6); }
SECTIONS {
    . = 0x10000000000;
    .text : { *(.text .text.*) *(.ltext .ltext.*) *(.rodata .rodata.*) *(.lrodata .lrodata.*) } :text
    . = ALIGN(4096);
    .data : { BYTE(0); *(.data .data.*) } :data
    .bss : { *(.bss .bss.*) *(COMMON) } :data
    /DISCARD/ : { *(.comment) *(.eh_frame*) *(.note*) }
}
