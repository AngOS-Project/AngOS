BITS 32

global x86_enter_user_mode
global x86_user_syscall_entry
global x86_user_kernel_return
extern x86_user_syscall_dispatch

section .text

; void x86_enter_user_mode(void *entry, void *user_stack)
; Returns only after the user task invokes the exit syscall.
x86_enter_user_mode:
    push ebp
    push ebx
    push esi
    push edi
    mov [x86_user_kernel_esp], esp

    mov eax, [esp + 20]
    mov edx, [esp + 24]

    push dword 0x23
    push edx
    pushfd
    pop ecx
    and ecx, 0xFFFD8FFF       ; clear IOPL, NT and VM
    or ecx, 0x00000200        ; enable interrupts in Ring 3
    push ecx
    push dword 0x1B
    push eax

    mov cx, 0x23
    mov ds, cx
    mov es, cx
    mov fs, cx
    mov gs, cx
    iretd

; DPL3 interrupt gate target. The C dispatcher edits the saved return frame
; so a successful exit syscall returns to x86_user_kernel_return in Ring 0.
x86_user_syscall_entry:
    pushad
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    cld
    push esp
    call x86_user_syscall_dispatch
    add esp, 4
    popad
    iretd

x86_user_kernel_return:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov esp, [x86_user_kernel_esp]
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret

section .bss align=4
x86_user_kernel_esp: resd 1
