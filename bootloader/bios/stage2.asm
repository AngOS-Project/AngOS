BITS 16
ORG 0x8000

E820_BUFFER equ 0x5000
E820_COUNT equ 0x4FF0
E820_MAX_ENTRIES equ 128
SMAP_SIGNATURE equ 0x534D4150

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    cld

    mov si, start_message
    call print_string

    call enable_a20
    call verify_a20
    jc a20_error
    mov si, a20_message
    call print_string

    call collect_e820
    jc e820_error

    mov si, e820_message
    call print_string
    mov ax, [E820_COUNT]
    call print_hex16
    mov si, newline
    call print_string

    call check_cpu_features
    jc cpu_error

    mov si, cpu_message
    call print_string

halt:
    cli
    hlt
    jmp halt

enable_a20:
    in al, 0x92
    or al, 0x02
    and al, 0xFE
    out 0x92, al
    ret

verify_a20:
    pushf
    cli
    push ds
    push es
    push si
    push di

    xor ax, ax
    mov ds, ax
    mov ax, 0xFFFF
    mov es, ax
    mov si, 0x0500
    mov di, 0x0510

    mov al, [si]
    mov ah, [es:di]
    push ax

    mov byte [si], 0
    mov byte [es:di], 0xFF
    cmp byte [si], 0xFF
    jne .enabled
    mov byte [a20_result], 0
    jmp .restore

.enabled:
    mov byte [a20_result], 1

.restore:
    pop ax
    mov [es:di], ah
    mov [si], al

    pop di
    pop si
    pop es
    pop ds
    popf

    cmp byte [a20_result], 1
    jne .disabled
    clc
    ret

.disabled:
    stc
    ret

collect_e820:
    xor ebx, ebx
    mov di, E820_BUFFER
    xor bp, bp

.next:
    cmp bp, E820_MAX_ENTRIES
    jae .overflow

    mov dword [es:di + 20], 1
    mov eax, 0xE820
    mov edx, SMAP_SIGNATURE
    mov ecx, 24

    push ds
    push es
    push di
    push bp
    int 0x15
    pop bp
    pop di
    pop es
    pop ds

    jc .failed
    cmp eax, SMAP_SIGNATURE
    jne .failed
    cmp ecx, 20
    jb .failed

    add di, 24
    inc bp
    test ebx, ebx
    jnz .next

    mov [E820_COUNT], bp
    clc
    ret

.overflow:
.failed:
    mov [E820_COUNT], bp
    stc
    ret

check_cpu_features:
    pushfd
    pop eax
    mov ecx, eax
    xor eax, 0x200000
    push eax
    popfd
    pushfd
    pop eax
    push ecx
    popfd
    xor eax, ecx
    test eax, 0x200000
    jz .unsupported

    xor eax, eax
    cpuid
    cmp eax, 1
    jb .unsupported

    mov eax, 1
    cpuid
    test edx, 0x40
    jz .unsupported
    test edx, 0x20
    jz .unsupported

    mov eax, 0x80000000
    cpuid
    cmp eax, 0x80000001
    jb .unsupported

    mov eax, 0x80000001
    cpuid
    test edx, 0x20000000
    jz .unsupported

    clc
    ret

.unsupported:
    stc
    ret

a20_error:
    mov si, a20_error_message
    call print_string
    jmp halt

e820_error:
    mov si, e820_error_message
    call print_string
    jmp halt

cpu_error:
    mov si, cpu_error_message
    call print_string
    jmp halt

print_string:
    lodsb
    test al, al
    jz .done
    push ax
    push bx
    push si
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    pop si
    pop bx
    pop ax
    mov dx, 0x00E9
    out dx, al
    jmp print_string
.done:
    ret

print_hex16:
    mov cx, 4
.hex_digit:
    rol ax, 4
    push ax
    push bx
    push cx
    mov bx, ax
    and bx, 0x000F
    mov al, [hex_digits + bx]
    push ax
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    pop ax
    mov dx, 0x00E9
    out dx, al
    pop cx
    pop bx
    pop ax
    loop .hex_digit
    ret

start_message db 'AngOS BIOS stage 2', 13, 10, 0
a20_message db 'A20 gate enabled and verified.', 13, 10, 0
a20_error_message db 'Could not enable the A20 address line.', 13, 10, 0
e820_message db 'E820 entries: 0x', 0
cpu_message db 'CPU supports PAE, MSR and long mode.', 13, 10, 0
e820_error_message db 'BIOS E820 memory map collection failed.', 13, 10, 0
cpu_error_message db 'CPU lacks required x86-64 features.', 13, 10, 0
newline db 13, 10, 0
hex_digits db '0123456789ABCDEF'
a20_result db 0

times 8192 - ($ - $$) db 0
