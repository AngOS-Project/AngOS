#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <types.h>
#include <string.h>
#include <memory.h>
#include <syscall.h>
#include <elf32.h>
#include <arch/x86/gdt.h>
#include <arch/x86/io.h>
#include <arch/x86/user_process.h>
#include "../arch/x86/paging.h"

#define USER_STACK_TOP 0xBFFFF000U
#define USER_STACK_PAGES 4U
#define USER_STACK_BOTTOM (USER_STACK_TOP - USER_STACK_PAGES * PAGE_SIZE)
#define USER_KERNEL_STACK_SIZE (16U * 1024U)
#define USER_SYSCALL_WRITE_LIMIT 1024U
#define USER_CODE_SELECTOR 0x1BU
#define USER_DATA_SELECTOR 0x23U

typedef struct {
    u32 edi;
    u32 esi;
    u32 ebp;
    u32 esp_dummy;
    u32 ebx;
    u32 edx;
    u32 ecx;
    u32 eax;
    u32 eip;
    u32 cs;
    u32 eflags;
    u32 user_esp;
    u32 user_ss;
} x86_user_frame;

_Static_assert(sizeof(x86_user_frame) == 13U * sizeof(u32),
               "Invalid IA-32 user return frame");

typedef struct {
    u32 id;
    x86_user_process_state state;
    int exit_code;
    x86_address_space *address_space;
    x86_user_frame *frame;
    u8 kernel_stack[USER_KERNEL_STACK_SIZE] __attribute__((aligned(16)));
} x86_user_process;

static x86_user_process processes[X86_USER_PROCESS_MAX];
static x86_user_process *current_process;
static u32 next_process_id = 1;
static bool scheduler_active;

extern void x86_user_process_start(x86_user_frame *frame);
extern void x86_user_kernel_return(void);

static __attribute__((noreturn)) void user_process_halt(void)
{
    for (;;)
        __asm__ volatile("cli; hlt" ::: "memory");
}

static x86_user_process *find_process(u32 id)
{
    if (!id)
        return 0;
    for (u32 i = 0; i < X86_USER_PROCESS_MAX; ++i) {
        if (processes[i].state != X86_USER_PROCESS_UNUSED &&
            processes[i].id == id)
            return &processes[i];
    }
    return 0;
}

static x86_user_process *find_ready_after(const x86_user_process *after)
{
    u32 start = 0;
    if (after) {
        for (u32 i = 0; i < X86_USER_PROCESS_MAX; ++i) {
            if (&processes[i] == after) {
                start = i + 1U;
                break;
            }
        }
    }

    for (u32 offset = 0; offset < X86_USER_PROCESS_MAX; ++offset) {
        u32 index = (start + offset) % X86_USER_PROCESS_MAX;
        if (&processes[index] != after &&
            processes[index].state == X86_USER_PROCESS_READY)
            return &processes[index];
    }
    return 0;
}

u32 x86_user_process_create_elf(const void *data, size_t length)
{
    if (!data || !length || scheduler_active || next_process_id == 0)
        return 0;

    x86_user_process *process = 0;
    for (u32 i = 0; i < X86_USER_PROCESS_MAX; ++i) {
        if (processes[i].state == X86_USER_PROCESS_UNUSED) {
            process = &processes[i];
            break;
        }
    }
    if (!process)
        return 0;

    elf32_image image;
    if (!elf32_validate(data, length, &image) ||
        image.image_end > USER_STACK_BOTTOM)
        return 0;

    x86_address_space *space = x86_address_space_create();
    if (!space)
        return 0;

    if (!elf32_load_image(data, length, space, &image)) {
        x86_address_space_destroy(space);
        return 0;
    }

    for (u32 i = 0; i < USER_STACK_PAGES; ++i) {
        void *physical = phys_page_alloc_below(PHYS_DIRECT_MAP_LIMIT);
        if (!physical) {
            x86_address_space_destroy(space);
            return 0;
        }
        memset(phys_to_virt(physical), 0, PAGE_SIZE);
        void *virtual_address =
            (void *)(uintptr_t)(USER_STACK_BOTTOM + i * PAGE_SIZE);
        if (!x86_address_space_map_user_page_flags(
                space, physical, virtual_address, true)) {
            phys_page_free(physical);
            x86_address_space_destroy(space);
            return 0;
        }
    }

    memset(process, 0, sizeof(*process));
    process->id = next_process_id++;
    process->state = X86_USER_PROCESS_READY;
    process->address_space = space;

    u32 stack_top = (u32)(uintptr_t)
        (process->kernel_stack + sizeof(process->kernel_stack));
    process->frame = (x86_user_frame *)(uintptr_t)
        ((stack_top - sizeof(x86_user_frame)) & ~0x0FU);
    memset(process->frame, 0, sizeof(*process->frame));
    process->frame->eip = image.entry;
    process->frame->cs = USER_CODE_SELECTOR;
    process->frame->eflags = 0x202U;
    process->frame->user_esp = USER_STACK_TOP;
    process->frame->user_ss = USER_DATA_SELECTOR;

    return process->id;
}

static bool user_range_readable(u32 address, u32 length)
{
    if (!length)
        return true;
    if (length > USER_SYSCALL_WRITE_LIMIT ||
        address < 0x10000U ||
        address >= ELF32_USER_LIMIT ||
        length > ELF32_USER_LIMIT - address)
        return false;

    u32 first = address & ~(PAGE_SIZE - 1U);
    u32 last = (address + length - 1U) & ~(PAGE_SIZE - 1U);
    for (u32 page = first;; page += PAGE_SIZE) {
        if (!x86_paging_find_physaddr((void *)(uintptr_t)page))
            return false;
        if (page == last)
            break;
    }
    return true;
}

static u32 syscall_write_user(u32 address, u32 length)
{
    if (!user_range_readable(address, length))
        return (u32)-1;

    const char *message = (const char *)(uintptr_t)address;
    for (u32 i = 0; i < length; ++i) {
        u32 timeout = 100000U;
        while (timeout-- && !(inb(0x3FD) & 0x20U))
            ;
        if (!(inb(0x3FD) & 0x20U))
            return i;
        outb(0x3F8, (u8)message[i]);
    }
    return length;
}

static u32 *schedule_from_syscall(x86_user_frame *frame)
{
    x86_user_process *old = current_process;
    if (!old)
        user_process_halt();

    x86_user_process *next = find_ready_after(old);
    if (!next && old->state == X86_USER_PROCESS_READY) {
        old->state = X86_USER_PROCESS_RUNNING;
        return (u32 *)frame;
    }

    if (next) {
        if (!x86_address_space_activate(next->address_space))
            user_process_halt();

        current_process = next;
        next->state = X86_USER_PROCESS_RUNNING;
        x86_tss_set_kernel_stack((u32)(uintptr_t)
            (next->kernel_stack + sizeof(next->kernel_stack)));

        if (old->state == X86_USER_PROCESS_EXITED && old->address_space) {
            x86_address_space_destroy(old->address_space);
            old->address_space = 0;
        }
        return (u32 *)next->frame;
    }

    if (old->state == X86_USER_PROCESS_EXITED) {
        if (!x86_address_space_activate(0))
            user_process_halt();
        x86_tss_set_kernel_stack(0);
        if (old->address_space) {
            x86_address_space_destroy(old->address_space);
            old->address_space = 0;
        }
        current_process = 0;
        scheduler_active = false;
        return 0;
    }

    user_process_halt();
}

u32 *x86_user_syscall_dispatch(u32 *raw_frame)
{
    x86_user_frame *frame = (x86_user_frame *)raw_frame;
    if (!frame || !current_process)
        user_process_halt();

    current_process->frame = frame;
    switch (frame->eax) {
    case ANGOS_SYSCALL_GET_TASK_ID:
        frame->eax = current_process->id;
        return raw_frame;

    case ANGOS_SYSCALL_WRITE:
        frame->eax = syscall_write_user(frame->ebx, frame->ecx);
        return raw_frame;

    case ANGOS_SYSCALL_YIELD:
        current_process->state = X86_USER_PROCESS_READY;
        return schedule_from_syscall(frame);

    case ANGOS_SYSCALL_EXIT:
        current_process->exit_code = (int)frame->ebx;
        current_process->state = X86_USER_PROCESS_EXITED;
        return schedule_from_syscall(frame);

    default:
        frame->eax = (u32)-1;
        return raw_frame;
    }
}

bool x86_user_process_run(void)
{
    if (scheduler_active || current_process)
        return false;

    x86_user_process *first = find_ready_after(0);
    if (!first)
        return true;
    if (!first->address_space || !first->frame ||
        !x86_address_space_activate(first->address_space))
        return false;

    scheduler_active = true;
    current_process = first;
    first->state = X86_USER_PROCESS_RUNNING;
    x86_tss_set_kernel_stack((u32)(uintptr_t)
        (first->kernel_stack + sizeof(first->kernel_stack)));

    x86_user_process_start(first->frame);

    if (scheduler_active || current_process)
        return false;
    x86_tss_set_kernel_stack(0);
    return true;
}

bool x86_user_process_get_exit_code(u32 id, int *exit_code)
{
    x86_user_process *process = find_process(id);
    if (!process || !exit_code ||
        process->state != X86_USER_PROCESS_EXITED)
        return false;
    *exit_code = process->exit_code;
    return true;
}

u32 x86_user_process_count(void)
{
    u32 count = 0;
    for (u32 i = 0; i < X86_USER_PROCESS_MAX; ++i) {
        if (processes[i].state == X86_USER_PROCESS_READY ||
            processes[i].state == X86_USER_PROCESS_RUNNING)
            ++count;
    }
    return count;
}
