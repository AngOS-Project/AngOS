BITS 16
ORG 0x8000

%define E820_BUFFER 0x5000
%define E820_MAX_ENTRIES 64

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    cld

    call collect_e820
    jc e820_failed

%ifdef BIOS_SMOKE_TEST
    mov si, e820_message
    call debugcon_string
    mov si, smoke_message
    call debugcon_string
%endif

    mov si, loaded_message
    call print_string

halt:
    cli
    hlt
    jmp halt

e820_failed:
    mov si, e820_failed_message
    call print_string
    jmp halt

collect_e820:
    push ds
    push es
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov word [e820_offset], E820_BUFFER
    mov word [e820_count], 0
    mov word [e820_usable_count], 0
    xor ebx, ebx

.next:
    mov di, [e820_offset]
    mov dword [es:di + 20], 1
    mov eax, 0xE820
    mov edx, 0x534D4150
    mov ecx, 24
    int 0x15
    jc .failed
    cmp eax, 0x534D4150
    jne .failed
    cmp ecx, 20
    je .size_valid
    cmp ecx, 24
    jne .failed

.size_valid:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov di, [e820_offset]
    inc word [e820_count]
    mov eax, [es:di + 8]
    or eax, [es:di + 12]
    jz .continue
    cmp dword [es:di + 16], 1
    jne .continue
    cmp ecx, 20
    je .usable
    test dword [es:di + 20], 1
    jz .continue

.usable:
    inc word [e820_usable_count]

.continue:
    add word [e820_offset], 24
    test ebx, ebx
    jz .complete
    cmp word [e820_count], E820_MAX_ENTRIES
    jae .failed
    jmp .next

.complete:
    cmp word [e820_usable_count], 0
    je .failed
    pop es
    pop ds
    clc
    ret

.failed:
    pop es
    pop ds
    stc
    ret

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

e820_message db 'ANGOS_BIOS_E820_PASS', 13, 10, 0
smoke_message db 'ANGOS_BIOS_STAGE2_PASS', 13, 10, 0
%endif

e820_failed_message db 'AngOS BIOS: E820 memory map collection failed.', 13, 10, 0
loaded_message db 'AngOS BIOS stage 2 loaded successfully.', 13, 10
               db 'BIOS E820 memory map collected.', 13, 10
               db 'Kernel loading and TSBP handoff are not implemented yet.', 13, 10, 0

e820_offset dw 0
e820_count dw 0
e820_usable_count dw 0

times 8192 - ($ - $$) db 0
