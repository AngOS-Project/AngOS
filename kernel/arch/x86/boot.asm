BITS 32

section .tsbp
align 4
global angos_x86_tosaithe_header
extern angos_x86_stack_top

angos_x86_tosaithe_header:
    dd 0x50425354
    dd 1
    dd 1
    dd 0
    dd angos_x86_stack_top

section .text.entry
global angos_x86_entry
extern angos_x86_main

angos_x86_entry:
    cli
    cld
    mov esp, angos_x86_stack_top
    and esp, -16
    sub esp, 12
    push eax
    call angos_x86_main
.halt:
    cli
    hlt
    jmp .halt
