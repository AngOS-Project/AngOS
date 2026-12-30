BITS 16

section .text16
global stage2_start
global bios_kernel_file_size
global bios_e820_count
extern bios_loader_main
extern bios_kernel_entry
extern bios_kernel_stack
extern __bss_start
extern __bss_end

%define E820_BUFFER 0x5000
%define E820_MAX_ENTRIES 64
%define KERNEL_HEADER_LBA 17
%define KERNEL_DATA_LBA 18
%define KERNEL_BUFFER_LIMIT 0x60000

stage2_start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    cld
    mov [boot_drive], dl

    call collect_e820
    jc e820_failed

%ifdef BIOS_SMOKE_TEST
    mov si, e820_message
    call debugcon_string
    mov si, smoke_message
    call debugcon_string
    jmp halt
%endif

    call load_kernel
    jc disk_error

    mov si, loaded_message
    call print_string

    in al, 0x92
    or al, 0x02
    and al, 0xFE
    out 0x92, al

    cli
    lgdt [gdt_descriptor]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:protected_mode_entry

e820_failed:
    mov si, e820_failed_message
    call print_string
    jmp halt

disk_error:
    mov si, disk_error_message
    call print_string
    jmp halt

halt:
    cli
    hlt
    jmp halt

collect_e820:
    push ds
    push es
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov word [e820_offset], E820_BUFFER
    mov word [bios_e820_count], 0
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
    inc word [bios_e820_count]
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
    cmp word [bios_e820_count], E820_MAX_ENTRIES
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

load_kernel:
    mov word [disk_packet + 2], 1
    mov word [disk_packet + 4], 0
    mov word [disk_packet + 6], 0x6000
    mov dword [disk_packet + 8], KERNEL_HEADER_LBA
    mov dword [disk_packet + 12], 0
    call bios_disk_read
    jc .failed

    mov ax, 0x6000
    mov es, ax
    cmp dword [es:0], 0x4B474E41
    jne .failed
    cmp dword [es:4], 0x314E5245
    jne .failed
    cmp dword [es:16], 1
    jne .failed
    cmp dword [es:20], 24
    jne .failed

    mov eax, [es:8]
    cmp eax, 64
    jb .failed
    cmp eax, KERNEL_BUFFER_LIMIT
    ja .failed
    mov [bios_kernel_file_size], eax

    mov eax, [es:12]
    test eax, eax
    jz .failed
    cmp eax, 768
    ja .failed
    mov ebx, [bios_kernel_file_size]
    add ebx, 511
    shr ebx, 9
    cmp eax, ebx
    jne .failed
    mov [kernel_sectors_remaining], ax

    mov word [disk_packet + 2], 0
    mov word [disk_packet + 4], 0
    mov word [disk_packet + 6], 0x2000
    mov dword [disk_packet + 8], KERNEL_DATA_LBA
    mov dword [disk_packet + 12], 0

.read_chunk:
    mov ax, [kernel_sectors_remaining]
    test ax, ax
    jz .complete

    cmp ax, 127
    jbe .chunk_size_ready
    mov ax, 127

.chunk_size_ready:
    mov [kernel_chunk_sectors], ax
    mov [disk_packet + 2], ax
    call bios_disk_read
    jc .failed

    mov ax, [kernel_chunk_sectors]
    sub [kernel_sectors_remaining], ax
    movzx eax, ax
    add dword [disk_packet + 8], eax
    shl ax, 5
    add [disk_packet + 6], ax
    jmp .read_chunk

.complete:
    clc
    ret

.failed:
    xor ax, ax
    mov es, ax
    stc
    ret

bios_disk_read:
    push ds
    xor ax, ax
    mov ds, ax
    mov si, disk_packet
    mov dl, [boot_drive]
    mov ah, 0x42
    int 0x13
    pop ds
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
disk_error_message db 'AngOS BIOS: kernel image read failed.', 13, 10, 0
loaded_message db 'AngOS BIOS stage 2 loaded the kernel image.', 13, 10, 0

boot_drive db 0
e820_offset dw 0
e820_usable_count dw 0
kernel_sectors_remaining dw 0
kernel_chunk_sectors dw 0

align 4
disk_packet:
    db 0x10, 0
    dw 0
    dw 0
    dw 0
    dq 0

bios_kernel_file_size dd 0
bios_e820_count dw 0

align 8
gdt:
    dq 0x0000000000000000
    dq 0x00CF9A000000FFFF
    dq 0x00CF92000000FFFF
    dq 0x00AF9A000000FFFF
gdt_end:

gdt_descriptor:
    dw gdt_end - gdt - 1
    dd gdt

section .text32
BITS 32

protected_mode_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x8F000
    and esp, -16

    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi
    xor eax, eax
    rep stosb

    call bios_loader_main
    test eax, eax
    jz protected_mode_failed

    mov eax, cr4
    or eax, (1 << 5) | (1 << 4)
    mov cr4, eax

    mov ecx, 0xC0000080
    rdmsr
    or eax, (1 << 8)
    wrmsr

    mov eax, 0x10000
    mov cr3, eax

    mov eax, cr0
    or eax, (1 << 31) | 1
    mov cr0, eax
    jmp 0x18:long_mode_entry

protected_mode_failed:
    mov esi, protected_fail_message
    call debugcon_string32

.failed_halt:
    cli
    hlt
    jmp .failed_halt

debugcon_string32:
    lodsb
    test al, al
    jz .done
    mov dx, 0xE9
    out dx, al
    jmp debugcon_string32
.done:
    ret

protected_fail_message db 'ANGOS_BIOS_LOADER_FAIL', 13, 10, 0

section .text64
BITS 64

long_mode_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    cld

    mov eax, bios_kernel_stack
    mov rsp, [rax]
    and rsp, -16
    sub rsp, 8
    mov qword [rsp], 0

    mov rdi, 0x90000
    mov eax, bios_kernel_entry
    mov rax, [rax]
    jmp rax
