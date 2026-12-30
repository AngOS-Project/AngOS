BITS 16
ORG 0x8000

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    cld

%ifdef BIOS_SMOKE_TEST
    mov si, smoke_message
    call debugcon_string
%endif

    mov si, loaded_message
    call print_string

halt:
    cli
    hlt
    jmp halt

print_string:
    lodsb
    test al, al
    jz .done
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    jmp print_string
.done:
    ret

%ifdef BIOS_SMOKE_TEST
debugcon_string:
    lodsb
    test al, al
    jz .done
    mov dx, 0xE9
    out dx, al
    jmp debugcon_string
.done:
    ret

smoke_message db 'ANGOS_BIOS_STAGE2_PASS', 13, 10, 0
%endif

loaded_message db 'AngOS BIOS stage 2 loaded successfully.', 13, 10
               db 'Kernel loading and TSBP handoff are not implemented yet.', 13, 10, 0

times 8192 - ($ - $$) db 0
