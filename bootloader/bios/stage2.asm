BITS 16
ORG 0x8000

E820_BUFFER equ 0x5000
E820_COUNT equ 0x4FF0
VBE_CONTROLLER equ 0x6000
VBE_MODE_INFO equ 0x6200
SECTOR_BUFFER equ 0x7000
KERNEL_BUFFER_SEGMENT equ 0x2000
KERNEL_BUFFER_LIMIT equ 0x70000
E820_MAX_ENTRIES equ 64
HANDOFF_MAP equ 0x18000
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

    mov [boot_drive], dl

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

    call init_disk
    jc disk_error
    call load_kernel
    jc kernel_error
    mov si, kernel_message
    call print_string

    call enter_long_mode

halt:
    cli
    hlt
    jmp halt

enter_long_mode:
    cli
    cld
    xor ax, ax
    mov es, ax
    mov di, 0x1000
    mov ax, 0x1000
    mov es, ax
    xor di, di
    xor eax, eax
    mov ecx, (7 * 4096) / 4
    rep stosd

    mov dword [es:0], 0x11003
    mov dword [es:511 * 8], 0x16003
    mov ax, 0x1100
    mov es, ax
    xor di, di
    mov eax, 0x12003
    mov ecx, 4
.pdpt:
    stosd
    xor edx, edx
    xchg eax, edx
    stosd
    xchg eax, edx
    add eax, 0x1000
    loop .pdpt

    mov ax, 0x1200
    mov es, ax
    xor di, di
    mov eax, 0x83
    mov ecx, 2048
.pages:
    stosd
    xor edx, edx
    xchg eax, edx
    stosd
    xchg eax, edx
    add eax, 0x200000
    loop .pages

    mov ax, 0x1700
    mov es, ax
    xor di, di
    xor eax, eax
    mov ecx, 1024
    rep stosd
    mov dword [es:0], 0x200083

    mov ax, 0x1600
    mov es, ax
    mov dword [es:510 * 8], 0x17003

    lgdt [long_gdt_ptr]
    mov eax, cr4
    or eax, 1 << 5
    mov cr4, eax
    mov eax, 0x10000
    mov cr3, eax
    mov ecx, 0xC0000080
    rdmsr
    or eax, 1 << 8
    wrmsr
    mov eax, cr0
    or eax, 0x80000001
    mov cr0, eax
    jmp 0x08:long_entry

BITS 64
long_entry:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor eax, eax
    mov fs, ax
    mov gs, ax
    mov rsp, 0x90000
    mov rsi, long_message
    mov dx, 0xE9
.log:
    lodsb
    test al, al
    jz .validate
    out dx, al
    jmp .log
.validate:
    mov rsi, validate_start_message
    call log64
    call validate_elf64
    jc .invalid_elf
    mov rsi, validate_done_message
    call log64
    call load_elf64_segments
    jc .no_memory
    mov rsi, elf_headers_message
    call log64
    mov rsi, elf_segments_message
    call log64
    call build_handoff
    mov rdi, loader_data
    mov rsp, [0xFFFFFFFF80000010]
    and rsp, -16
    xor rbp, rbp
    mov rax, [kernel_entry]
    jmp rax
.invalid_elf:
    mov rsi, elf_invalid_message
    call log64
    jmp .stop
.no_memory:
    mov rsi, elf_memory_message
    call log64
.stop:
    cli
    hlt
    jmp .stop

log64:
    mov dx, 0xE9
.report:
    lodsb
    test al, al
    jz .done
    out dx, al
    jmp .report
.done:
    ret


validate_elf64:
    mov rsi, validate_enter_message
    call log64
    mov rsi, 0x20000
    cmp dword [kernel_file_size], 64
    jb .bad
    mov rsi, validate_size_message
    call log64
    mov rsi, 0x20000
    cmp word [rsi + 16], 2
    jne .bad
    cmp dword [rsi + 20], 1
    jne .bad
    cmp word [rsi + 52], 64
    jne .bad
    cmp word [rsi + 54], 56
    jne .bad
    movzx ecx, word [rsi + 56]
    test ecx, ecx
    jz .bad
    mov rax, [rsi + 32]
    cmp rax, 64
    jb .bad
    cmp rax, 0x70000
    ja .bad
    imul rdx, rcx, 56
    add rdx, rax
    jc .bad
    mov edi, [kernel_file_size]
    cmp rdx, rdi
    ja .bad
    add rsi, rax
    mov rax, [0x20018]
    mov [kernel_entry], rax
    mov word [kernel_load_count], 0
    mov byte [kernel_entry_valid], 0
.next:
    cmp dword [rsi], 1
    jne .skip
    mov rax, [rsi + 8]
    mov rdx, [rsi + 32]
    mov rdi, [rsi + 40]
    cmp rdx, rdi
    ja .bad
    add rax, rdx
    jc .bad
    mov edi, [kernel_file_size]
    cmp rax, rdi
    ja .bad
    mov rax, [rsi + 16]
    mov rdx, 0xFFFFFFFF80000000
    cmp rax, rdx
    jb .bad
    sub rax, rdx
    add rax, [rsi + 40]
    jc .bad
    cmp rax, 0x200000
    ja .bad
    inc word [kernel_load_count]
    test dword [rsi + 4], 1
    jz .skip
    mov rax, [kernel_entry]
    cmp rax, [rsi + 16]
    jb .skip
    sub rax, [rsi + 16]
    cmp rax, [rsi + 40]
    jae .skip
    mov byte [kernel_entry_valid], 1
.skip:
    add rsi, 56
    dec ecx
    jz .finished
    jmp near .next
.finished:
    cmp word [kernel_load_count], 0
    je .bad
    cmp byte [kernel_entry_valid], 1
    jne .bad
    clc
    ret
.bad:
    stc
    ret

load_elf64_segments:
    mov rbx, 0x200000
    movzx ecx, word [E820_COUNT]
    mov rsi, E820_BUFFER
.find_memory:
    test ecx, ecx
    jz .bad
    cmp dword [rsi + 16], 1
    jne .next_region
    mov rax, [rsi]
    cmp rax, rbx
    ja .next_region
    add rax, [rsi + 8]
    jc .next_region
    cmp rax, 0x400000
    jae .memory_found
.next_region:
    add rsi, 24
    dec ecx
    jmp .find_memory
.memory_found:
    mov rdi, rbx
    xor eax, eax
    mov ecx, 0x200000 / 8
    rep stosq
    mov rsi, 0x20000
    add rsi, [rsi + 32]
    movzx ecx, word [0x20038]
.next_segment:
    cmp dword [rsi], 1
    jne .skip
    push rcx
    push rsi
    mov rdi, [rsi + 16]
    mov rax, 0xFFFFFFFF80000000
    sub rdi, rax
    add rdi, rbx
    mov rcx, [rsi + 32]
    mov rdx, [rsi + 40]
    sub rdx, rcx
    mov rax, [rsi + 8]
    add rax, 0x20000
    mov rsi, rax
    rep movsb
    mov rcx, rdx
    xor eax, eax
    rep stosb
    pop rsi
    pop rcx
.skip:
    add rsi, 56
    loop .next_segment
    clc
    ret
.bad:
    stc
    ret

build_handoff:
    mov rsi, E820_BUFFER
    movzx ecx, word [E820_COUNT]
    mov rdi, HANDOFF_MAP
    xor ebx, ebx
.map:
    test ecx, ecx
    jz .finish_map
    push rcx
    push rsi
    cmp dword [rsi + 16], 1
    jne .non_usable
    mov r8, [rsi]
    mov r9, r8
    add r9, [rsi + 8]
    jc .next_entry

    mov rax, r8
    mov rdx, r9
    cmp rdx, 0x5000
    jbe .after_low_reservation
    cmp rax, 0x5000
    jae .after_low_reservation
    mov rdx, 0x5000
    call append_usable

.after_low_reservation:
    mov rax, r8
    cmp rax, 0x91000
    jae .low_start_ready
    mov rax, 0x91000
.low_start_ready:
    mov rdx, r9
    cmp rdx, 0x200000
    jbe .after_kernel_reservation
    mov rdx, 0x200000
.after_kernel_reservation:
    call append_usable

    mov rax, r8
    cmp rax, 0x400000
    jae .next_entry
    mov rax, 0x400000
    mov rdx, r9
    call append_usable
    jmp .next_entry

.non_usable:
    mov rax, [rsi]
    stosq
    mov rax, [rsi + 8]
    stosq
    mov eax, [rsi + 16]
    cmp eax, 2
    je .acpi_reclaimable
    cmp eax, 3
    je .acpi_nvs
    cmp eax, 4
    je .runtime_code
    cmp eax, 5
    je .bad_memory
    cmp eax, 7
    je .persistent
    mov eax, 1
    jmp .store_type
.acpi_reclaimable:
    mov eax, 2
    jmp .store_type
.acpi_nvs:
    mov eax, 3
    jmp .store_type
.runtime_code:
    mov eax, 4
    jmp .store_type
.bad_memory:
    mov eax, 6
    jmp .store_type
.persistent:
    mov eax, 7
.store_type:
    stosd
    xor eax, eax
    stosd
    inc ebx

.next_entry:
    pop rsi
    add rsi, 24
    pop rcx
    dec ecx
    jmp .map

.finish_map:
    mov rax, 0x5000
    stosq
    mov rax, 0x8C000
    stosq
    mov eax, 0x1000
    stosd
    xor eax, eax
    stosd
    inc ebx

    mov rax, 0x200000
    stosq
    mov rax, 0x200000
    stosq
    mov eax, 0x1001
    stosd
    xor eax, eax
    stosd
    inc ebx

    mov dword [loader_data], 0x444C5354
    mov dword [loader_data + 4], 1
    mov qword [loader_data + 24], HANDOFF_MAP
    mov [loader_data + 32], ebx
    mov qword [loader_data + 40], kernel_mapping
    mov dword [loader_data + 48], 1
    mov qword [kernel_mapping], 0x200000
    mov rax, 0xFFFFFFFF80000000
    mov [kernel_mapping + 8], rax
    mov qword [kernel_mapping + 16], 0x200000
    mov dword [kernel_mapping + 24], 7
    mov eax, [VBE_MODE_INFO + 40]
    mov [loader_data + 112], rax
    movzx eax, word [VBE_MODE_INFO + 16]
    movzx edx, word [VBE_MODE_INFO + 20]
    imul rax, rdx
    mov [loader_data + 120], rax
    mov ax, [VBE_MODE_INFO + 18]
    mov [loader_data + 128], ax
    mov ax, [VBE_MODE_INFO + 20]
    mov [loader_data + 130], ax
    mov ax, [VBE_MODE_INFO + 16]
    mov [loader_data + 132], ax
    movzx ax, byte [VBE_MODE_INFO + 25]
    mov [loader_data + 134], ax
    mov al, [VBE_MODE_INFO + 31]
    mov [loader_data + 136], al
    mov al, [VBE_MODE_INFO + 32]
    mov [loader_data + 137], al
    mov al, [VBE_MODE_INFO + 33]
    mov [loader_data + 138], al
    mov al, [VBE_MODE_INFO + 34]
    mov [loader_data + 139], al
    mov al, [VBE_MODE_INFO + 35]
    mov [loader_data + 140], al
    mov al, [VBE_MODE_INFO + 36]
    mov [loader_data + 141], al
    ret

append_usable:
    cmp rax, rdx
    jae .done
    push rax
    stosq
    mov rax, rdx
    pop rdx
    sub rax, rdx
    stosq
    xor eax, eax
    stosd
    xor eax, eax
    stosd
    inc ebx
.done:
    ret

align 8
loader_data: times 144 db 0
kernel_mapping: times 32 db 0

BITS 16
align 8
long_gdt:
    dq 0
    dq 0x00AF9A000000FFFF
    dq 0x00CF92000000FFFF
long_gdt_end:
long_gdt_ptr:
    dw long_gdt_end - long_gdt - 1
    dd long_gdt
long_message db 'BIOS entered x86-64 long mode.', 13, 10, 0
validate_start_message db 'Starting ELF64 validation.', 13, 10, 0
validate_enter_message db 'Entered ELF64 validator.', 13, 10, 0
validate_size_message db 'ELF64 file size accepted.', 13, 10, 0
validate_done_message db 'ELF64 validation returned.', 13, 10, 0
elf_headers_message db 'ELF64 program headers validated.', 13, 10, 0
elf_segments_message db 'ELF64 loadable segments copied and zero-filled.', 13, 10, 0
elf_invalid_message db 'BIOS error: invalid ELF64 kernel.', 13, 10, 0
elf_memory_message db 'BIOS error: no suitable kernel memory region.', 13, 10, 0
align 8
kernel_entry dq 0
kernel_load_count dw 0
kernel_entry_valid db 0

init_disk:
    mov byte [edd_supported], 0
    mov bx, 0x55AA
    mov ah, 0x41
    mov dl, [boot_drive]
    int 0x13
    jc .geometry
    cmp bx, 0xAA55
    jne .geometry
    test cx, 1
    jz .geometry
    mov byte [edd_supported], 1

.geometry:
    mov ah, 0x08
    mov dl, [boot_drive]
    int 0x13
    jc .failed
    and cl, 0x3F
    xor ch, ch
    mov [sectors_per_track], cx
    xor ax, ax
    mov al, dh
    inc ax
    mov [head_count], ax
    cmp word [sectors_per_track], 0
    je .failed
    cmp word [head_count], 0
    je .failed
    clc
    ret

.failed:
    stc
    ret

read_sector:
    mov [read_lba], eax
    mov [disk_address_packet + 4], bx
    mov [disk_address_packet + 8], eax
    mov dword [disk_address_packet + 12], 0
    mov ax, es
    mov [disk_address_packet + 6], ax

    cmp byte [edd_supported], 0
    je .chs_start

    mov byte [disk_retries], 3
.edd_retry:
    push ds
    push es
    push bx
    push cx
    push dx
    push si
    push di
    push bp
    mov si, disk_address_packet
    mov dl, [boot_drive]
    mov ah, 0x42
    int 0x13
    pop bp
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop es
    pop ds
    jnc .done

    push ds
    push es
    push bx
    push cx
    push dx
    push si
    push di
    push bp
    xor ah, ah
    mov dl, [boot_drive]
    int 0x13
    pop bp
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop es
    pop ds

    dec byte [disk_retries]
    jnz .edd_retry

.chs_start:
    mov eax, [read_lba]
    xor edx, edx
    movzx ecx, word [sectors_per_track]
    div ecx
    mov [chs_sector], dl
    inc byte [chs_sector]

    xor edx, edx
    movzx ecx, word [head_count]
    div ecx
    mov [chs_head], dl
    mov [chs_cylinder], ax

    mov byte [disk_retries], 3
.chs_retry:
    push ds
    push es
    push bx
    push cx
    push dx
    push si
    push di
    push bp

    mov ax, [disk_address_packet + 6]
    mov es, ax
    mov bx, [disk_address_packet + 4]

    mov ax, [chs_cylinder]
    mov ch, al
    mov al, ah
    and al, 0x03
    shl al, 6
    mov cl, [chs_sector]
    or cl, al
    mov dh, [chs_head]
    mov dl, [boot_drive]
    mov ax, 0x0201
    int 0x13

    pop bp
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop es
    pop ds
    jnc .done

    push ds
    push es
    push bx
    push cx
    push dx
    push si
    push di
    push bp
    xor ah, ah
    mov dl, [boot_drive]
    int 0x13
    pop bp
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop es
    pop ds

    dec byte [disk_retries]
    jnz .chs_retry
    stc
    ret

.done:
    clc
    ret

fat_next_cluster:
    shl eax, 2
    mov ecx, eax
    shr eax, 9
    and ecx, 0x01FF
    add eax, [fat_start_lba]
    mov [fat_sector_lba], eax
    mov [fat_entry_offset], cx

    xor ax, ax
    mov es, ax
    mov bx, SECTOR_BUFFER
    mov eax, [fat_sector_lba]
    call read_sector
    jc .failed

    mov si, SECTOR_BUFFER
    add si, [fat_entry_offset]
    mov eax, [es:si]
    and eax, 0x0FFFFFFF
    clc
    ret

.failed:
    stc
    ret

load_kernel:
    cmp word [0x7C0B], 512
    jne .failed
    movzx eax, byte [0x7C0D]
    test eax, eax
    jz .failed
    mov [sectors_per_cluster], eax

    movzx eax, word [0x7C0E]
    mov [reserved_sectors], eax
    movzx eax, byte [0x7C10]
    test eax, eax
    jz .failed
    mov [fat_count], eax

    mov eax, [0x7C24]
    test eax, eax
    jz .failed
    mov [fat_size], eax

    mov eax, [0x7C1C]
    mov [hidden_sectors], eax
    add eax, [reserved_sectors]
    mov [fat_start_lba], eax

    mov eax, [fat_count]
    mul dword [fat_size]
    test edx, edx
    jnz .failed
    add eax, [fat_start_lba]
    mov [data_start_lba], eax

    mov eax, [0x7C2C]
    and eax, 0x0FFFFFFF
    cmp eax, 2
    jb .failed
    mov [current_cluster], eax

.root_cluster:
    mov eax, [current_cluster]
    sub eax, 2
    mul dword [sectors_per_cluster]
    test edx, edx
    jnz .failed
    add eax, [data_start_lba]
    mov [current_lba], eax
    mov eax, [sectors_per_cluster]
    mov [cluster_sectors_remaining], eax

.root_sector:
    mov eax, [current_lba]
    xor bx, bx
    mov es, bx
    mov bx, SECTOR_BUFFER
    call read_sector
    jc .failed

    mov word [dir_scan_offset], 0
.scan_entry:
    mov di, SECTOR_BUFFER
    add di, [dir_scan_offset]
    cmp byte [es:di], 0
    je .failed
    cmp byte [es:di], 0xE5
    je .next_entry
    cmp byte [es:di + 11], 0x0F
    je .next_entry
    test byte [es:di + 11], 0x18
    jnz .next_entry

    push di
    mov si, kernel_name
    mov cx, 11
    repe cmpsb
    pop di
    je .kernel_found

.next_entry:
    add word [dir_scan_offset], 32
    cmp word [dir_scan_offset], SECTOR_BUFFER + 512 - SECTOR_BUFFER
    jb .scan_entry

    inc dword [current_lba]
    dec dword [cluster_sectors_remaining]
    jnz .root_sector

    mov eax, [current_cluster]
    call fat_next_cluster
    jc .failed
    cmp eax, 0x0FFFFFF8
    jae .failed
    cmp eax, 2
    jb .failed
    mov [current_cluster], eax
    jmp .root_cluster

.kernel_found:
    mov si, kernel_found_message
    call print_string
    mov eax, [es:di + 28]
    test eax, eax
    jz .failed
    cmp eax, KERNEL_BUFFER_LIMIT
    ja .failed
    mov [kernel_file_size], eax

    movzx eax, word [es:di + 20]
    shl eax, 16
    mov ax, [es:di + 26]
    and eax, 0x0FFFFFFF
    cmp eax, 2
    jb .failed
    mov [current_cluster], eax

    mov eax, [kernel_file_size]
    add eax, 511
    shr eax, 9
    mov [file_sectors_remaining], eax
    mov word [kernel_dest_offset], 0
    mov word [kernel_dest_segment], KERNEL_BUFFER_SEGMENT

.file_cluster:
    mov eax, [current_cluster]
    sub eax, 2
    mul dword [sectors_per_cluster]
    test edx, edx
    jnz .failed
    add eax, [data_start_lba]
    mov [current_lba], eax
    mov eax, [sectors_per_cluster]
    mov [cluster_sectors_remaining], eax

.file_sector:
    cmp dword [file_sectors_remaining], 0
    je .kernel_loaded

    mov eax, [current_lba]
    mov bx, [kernel_dest_offset]
    mov dx, [kernel_dest_segment]
    mov es, dx
    call read_sector
    jc .failed

    add word [kernel_dest_offset], 512
    jnc .no_segment_wrap
    add word [kernel_dest_segment], 0x1000
.no_segment_wrap:
    inc dword [current_lba]
    dec dword [file_sectors_remaining]
    dec dword [cluster_sectors_remaining]
    jnz .file_sector

    cmp dword [file_sectors_remaining], 0
    je .kernel_loaded

    mov eax, [current_cluster]
    call fat_next_cluster
    jc .failed
    cmp eax, 0x0FFFFFF8
    jae .failed
    cmp eax, 2
    jb .failed
    mov [current_cluster], eax
    jmp .file_cluster

.kernel_loaded:
    mov si, kernel_bytes_message
    call print_string
    mov ax, KERNEL_BUFFER_SEGMENT
    mov es, ax
    xor di, di
    cmp dword [es:di], 0x464C457F
    jne .failed
    cmp byte [es:di + 4], 2
    jne .failed
    cmp byte [es:di + 5], 1
    jne .failed
    cmp word [es:di + 18], 0x003E
    jne .failed
    clc
    ret

.failed:
    stc
    ret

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

disk_error:
    mov si, disk_error_message
    call print_string
    jmp halt

kernel_error:
    mov si, kernel_error_message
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
    mov dx, 0x00E9
    out dx, al
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    pop si
    pop bx
    pop ax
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
disk_error_message db 'BIOS disk services unavailable.', 13, 10, 0
kernel_message db 'FAT32 kernel ELF loaded.', 13, 10, 0
kernel_found_message db 'FAT32 root entry found.', 13, 10, 0
kernel_bytes_message db 'FAT32 file data read.', 13, 10, 0
kernel_error_message db 'FAT32 kernel ELF load failed.', 13, 10, 0
vbe_error_message db 'No supported VBE 32-bit linear framebuffer mode.', 13, 10, 0
newline db 13, 10, 0
hex_digits db '0123456789ABCDEF'
a20_result db 0
boot_drive db 0
edd_supported db 0
disk_retries db 0
sectors_per_track dw 0
head_count dw 0
read_lba dd 0
chs_sector db 0
chs_head db 0
chs_cylinder dw 0
reserved_sectors dd 0
sectors_per_cluster dd 0
fat_count dd 0
fat_size dd 0
hidden_sectors dd 0
fat_start_lba dd 0
data_start_lba dd 0
fat_sector_lba dd 0
fat_entry_offset dw 0
current_cluster dd 0
current_lba dd 0
cluster_sectors_remaining dd 0
dir_scan_offset dw 0
kernel_file_size dd 0
file_sectors_remaining dd 0
kernel_dest_segment dw 0
kernel_dest_offset dw 0
kernel_name db 'ANGOS   ELF'
align 4
disk_address_packet:
    db 0x10
    db 0
    dw 1
    dw 0
    dw 0
    dq 0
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
