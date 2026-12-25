BITS 16
ORG 0x7C00

STAGE2_LOAD_SEGMENT equ 0x0000
STAGE2_LOAD_OFFSET equ 0x8000
STAGE2_SECTORS equ 16

jmp short boot_start
nop
db 'ANGOS   '
dw 512
db 1
dw 32
db 2
dw 0
dw 0
db 0xF8
dw 0
dw 63
dw 255
dd 0
dd 131072
dd 1024
dw 0
dw 0
dd 2
dw 17
dw 18
times 12 db 0
db 0x80
db 0
db 0x29
dd 0xA2601028
db 'ANGOS BIOS '
db 'FAT32   '

boot_start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    cld

    mov [boot_drive], dl

    mov si, start_message
    call print_string

    mov bx, 0x55AA
    mov ah, 0x41
    mov dl, [boot_drive]
    int 0x13
    jc chs_load
    cmp bx, 0xAA55
    jne chs_load
    test cx, 1
    jz chs_load

    mov byte [retries], 3
.edd_retry:
    mov si, disk_address_packet
    mov dl, [boot_drive]
    mov ah, 0x42
    int 0x13
    jnc launch_stage2

    xor ah, ah
    mov dl, [boot_drive]
    int 0x13

    dec byte [retries]
    jnz .edd_retry

chs_load:
    call read_chs
    jc disk_error

launch_stage2:
    mov dl, [boot_drive]
    jmp STAGE2_LOAD_SEGMENT:STAGE2_LOAD_OFFSET

read_chs:
    mov ah, 0x08
    mov dl, [boot_drive]
    int 0x13
    jc .failed

    and cl, 0x3F
    xor ch, ch
    mov [sectors_per_track], cx
    cmp word [sectors_per_track], 0
    je .failed

    xor ax, ax
    mov al, dh
    inc ax
    mov [head_count], ax
    cmp word [head_count], 0
    je .failed

    mov ax, STAGE2_LOAD_SEGMENT
    mov es, ax
    mov bx, STAGE2_LOAD_OFFSET
    mov word [current_lba], 1
    mov byte [remaining], STAGE2_SECTORS

.next_sector:
    mov byte [retries], 3
.read_retry:
    mov ax, [current_lba]
    xor dx, dx
    div word [sectors_per_track]
    mov cl, dl
    inc cl

    xor dx, dx
    div word [head_count]
    mov ch, al
    mov al, ah
    and al, 0x03
    shl al, 6
    or cl, al
    mov dh, dl

    mov dl, [boot_drive]
    mov ax, 0x0201
    int 0x13
    jnc .sector_loaded

    xor ah, ah
    mov dl, [boot_drive]
    int 0x13

    dec byte [retries]
    jnz .read_retry
    jmp .failed

.sector_loaded:
    add bx, 512
    inc word [current_lba]
    dec byte [remaining]
    jnz .next_sector

    clc
    ret

.failed:
    stc
    ret

disk_error:
    mov si, error_message
    call print_string

halt:
    cli
    hlt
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
    jmp print_string
.done:
    ret

boot_drive db 0
retries db 0
remaining db 0
current_lba dw 0
sectors_per_track dw 0
head_count dw 0

start_message db 'AngOS BIOS loader', 13, 10, 0
error_message db 'BIOS disk read failed', 13, 10, 0

align 4
disk_address_packet:
    db 0x10
    db 0
    dw STAGE2_SECTORS
    dw STAGE2_LOAD_OFFSET
    dw STAGE2_LOAD_SEGMENT
    dq 1

times 510 - ($ - $$) db 0
dw 0xAA55
