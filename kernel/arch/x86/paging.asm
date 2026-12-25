global x86_load_page_directory

section .text
x86_load_page_directory:
    mov eax, [esp + 4]
    and eax, 0xFFFFF000
    mov cr4, ecx
    mov ecx, cr4
    or ecx, 0x10
    mov cr4, ecx
    mov cr3, eax
    mov ecx, cr0
    or ecx, 0x80000000
    mov cr0, ecx
    jmp .paging_enabled
.paging_enabled:
    mov eax, 1
    ret
