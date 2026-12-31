BITS 32

global x86_user_process_start
global x86_user_syscall_entry
global x86_user_kernel_return
extern x86_user_syscall_dispatch

section .text

; void x86_user_process_start(void *initial_frame)
; Save the kernel caller's callee-saved context, then restore the first user
; frame. The final process exit returns through x86_user_kernel_return.
x86_user_process_start:
    push ebp
    push ebx
    push esi
    push edi
    mov [x86_user_kernel_esp], esp

    mov eax, [esp + 20]
    mov esp, eax
    mov ax, 0x23
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    popad
    iretd

; The IDT DPL3 gate enters here on the current process's TSS kernel stack.
; The dispatcher returns the frame to resume (possibly another process).
; A zero return means all processes exited and the kernel caller should resume.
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
    test eax, eax
    jz x86_user_kernel_return
    mov esp, eax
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
