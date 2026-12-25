BITS 16
ORG 0x8000

E820_BUFFER equ 0x5000
E820_COUNT equ 0x4FF0
VBE_CONTROLLER equ 0x6000
VBE_MODE_INFO equ 0x6200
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

    call setup_vbe
    jc vbe_error
    mov si, vbe_message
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

setup_vbe:
    mov dword [VBE_CONTROLLER], 0x32454256
    xor ax, ax
    mov es, ax
    mov di, VBE_CONTROLLER
    mov ax, 0x4F00
    int 0x10
    cmp ax, 0x004F
    jne .failed
    cmp dword [VBE_CONTROLLER], 0x41534556
    jne .failed

    mov ax, [VBE_CONTROLLER + 14]
    mov [vbe_mode_list_offset], ax
    mov ax, [VBE_CONTROLLER + 16]
    mov [vbe_mode_list_segment], ax
    mov word [vbe_modes_remaining], 256

.next_mode:
    cmp word [vbe_modes_remaining], 0
    je .failed

    mov ax, [vbe_mode_list_segment]
    mov es, ax
    mov si, [vbe_mode_list_offset]
    mov bx, [es:si]
    add word [vbe_mode_list_offset], 2
    dec word [vbe_modes_remaining]
    cmp bx, 0xFFFF
    je .failed
    mov [vbe_candidate_mode], bx

    xor ax, ax
    mov es, ax
    mov di, VBE_MODE_INFO
    mov cx, [vbe_candidate_mode]
    mov ax, 0x4F01
    int 0x10
    cmp ax, 0x004F
    jne .next_mode

    mov ax, [VBE_MODE_INFO]
    and ax, 0x0091
    cmp ax, 0x0091
    jne .next_mode
    cmp byte [VBE_MODE_INFO + 25], 32
    jne .next_mode
    cmp byte [VBE_MODE_INFO + 27], 6
    jne .next_mode
    cmp word [VBE_MODE_INFO + 18], 640
    jb .next_mode
    cmp word [VBE_MODE_INFO + 20], 480
    jb .next_mode
    cmp dword [VBE_MODE_INFO + 40], 0
    je .next_mode
    cmp byte [VBE_MODE_INFO + 54], 0
    je .next_mode
    cmp byte [VBE_MODE_INFO + 56], 0
    je .next_mode
    cmp byte [VBE_MODE_INFO + 58], 0
    je .next_mode

    mov ax, [VBE_MODE_INFO + 18]
    shl ax, 2
    cmp [VBE_MODE_INFO + 50], ax
    jb .next_mode

    mov bx, [vbe_candidate_mode]
    or bx, 0x4000
    mov ax, 0x4F02
    int 0x10
    cmp ax, 0x004F
    jne .failed

    mov eax, [VBE_MODE_INFO + 40]
    mov [vbe_framebuffer_addr], eax
    mov ax, [VBE_MODE_INFO + 50]
    mov [vbe_framebuffer_pitch], ax
    mov ax, [VBE_MODE_INFO + 18]
    mov [vbe_framebuffer_width], ax
    mov ax, [VBE_MODE_INFO + 20]
    mov [vbe_framebuffer_height], ax
    mov al, [VBE_MODE_INFO + 25]
    mov [vbe_framebuffer_bpp], al
    mov al, [VBE_MODE_INFO + 54]
    mov [vbe_red_mask_size], al
    mov al, [VBE_MODE_INFO + 55]
    mov [vbe_red_mask_shift], al
    mov al, [VBE_MODE_INFO + 56]
    mov [vbe_green_mask_size], al
    mov al, [VBE_MODE_INFO + 57]
    mov [vbe_green_mask_shift], al
    mov al, [VBE_MODE_INFO + 58]
    mov [vbe_blue_mask_size], al
    mov al, [VBE_MODE_INFO + 59]
    mov [vbe_blue_mask_shift], al

    mov ax, [vbe_framebuffer_pitch]
    mul word [vbe_framebuffer_height]
    mov [vbe_framebuffer_size], ax
    mov [vbe_framebuffer_size + 2], dx
    add dword [vbe_framebuffer_size], 0x0FFF
    and dword [vbe_framebuffer_size], 0xFFFFF000

    clc
    ret

.failed:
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

vbe_error:
    mov si, vbe_error_message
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
vbe_message db 'VBE linear framebuffer enabled.', 13, 10, 0
vbe_error_message db 'No supported VBE 32-bit linear framebuffer mode.', 13, 10, 0
newline db 13, 10, 0
hex_digits db '0123456789ABCDEF'
a20_result db 0
vbe_mode_list_offset dw 0
vbe_mode_list_segment dw 0
vbe_modes_remaining dw 0
vbe_candidate_mode dw 0
vbe_framebuffer_addr dd 0
vbe_framebuffer_size dd 0
vbe_framebuffer_pitch dw 0
vbe_framebuffer_width dw 0
vbe_framebuffer_height dw 0
vbe_framebuffer_bpp db 0
vbe_red_mask_size db 0
vbe_red_mask_shift db 0
vbe_green_mask_size db 0
vbe_green_mask_shift db 0
vbe_blue_mask_size db 0
vbe_blue_mask_shift db 0

times 8192 - ($ - $$) db 0
