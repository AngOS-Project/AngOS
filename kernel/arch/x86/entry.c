#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <arch/x86/init.h>
#include <arch/x86/io.h>
#include <arch/timer.h>
#include <elf32.h>
#include <memory.h>
#include <string.h>
#include "paging.h"

extern void x86_enter_user_mode(void *entry, void *user_stack);
extern void x86_user_kernel_return(void);

static volatile bool user_exit_seen;
static volatile int user_exit_code;

static void serial_init(void)
{
    outb(0x3F9, 0);
    outb(0x3FB, 0x80);
    outb(0x3F8, 3);
    outb(0x3F9, 0);
    outb(0x3FB, 3);
    outb(0x3FA, 0xC7);
    outb(0x3FC, 0x0B);
}

static void serial_write(const char *message)
{
    while (*message) {
        unsigned int timeout = 100000;
        while (timeout-- && !(inb(0x3FD) & 0x20))
            ;
        if (inb(0x3FD) & 0x20)
            outb(0x3F8, (unsigned char)*message);
        ++message;
    }
}

static void elf_test_put16(u8 *p, u16 value)
{
    p[0] = (u8)value;
    p[1] = (u8)(value >> 8);
}

static void elf_test_put32(u8 *p, u32 value)
{
    p[0] = (u8)value;
    p[1] = (u8)(value >> 8);
    p[2] = (u8)(value >> 16);
    p[3] = (u8)(value >> 24);
}

void x86_user_syscall_dispatch(u32 *frame)
{
    if (!frame)
        for (;;)
            __asm__ volatile("cli; hlt" ::: "memory");

    /* pushad frame: EDI, ESI, EBP, ESP, EBX, EDX, ECX, EAX, then iret frame. */
    if (frame[9] != 0x1BU || frame[12] != 0x23U || frame[7] != 1U) {
        user_exit_code = -1;
    } else {
        user_exit_code = (int)frame[4];
    }
    user_exit_seen = true;

    frame[8] = (u32)(uintptr_t)x86_user_kernel_return;
    frame[9] = 0x08U;
}

static bool x86_elf32_address_space_test(void)
{
    static const u8 user_program[] = {
        0xB8, 0x01, 0x00, 0x00, 0x00, /* mov eax, 1: exit */
        0xBB, 0x2A, 0x00, 0x00, 0x00, /* mov ebx, 42: exit status */
        0xCD, 0x80,                   /* int 0x80 */
        0x0F, 0x0B                    /* ud2 if exit ever returns to user */
    };
    u8 elf[84 + sizeof(user_program)] = {0};
    elf[0] = 0x7F;
    elf[1] = 'E';
    elf[2] = 'L';
    elf[3] = 'F';
    elf[4] = 1;
    elf[5] = 1;
    elf[6] = 1;
    elf_test_put16(elf + 16, 2);
    elf_test_put16(elf + 18, 3);
    elf_test_put32(elf + 20, 1);
    elf_test_put32(elf + 24, 0x10000);
    elf_test_put32(elf + 28, 52);
    elf_test_put16(elf + 40, 52);
    elf_test_put16(elf + 42, 32);
    elf_test_put16(elf + 44, 1);

    elf_test_put32(elf + 52, 1);
    elf_test_put32(elf + 56, 84);
    elf_test_put32(elf + 60, 0x10000);
    elf_test_put32(elf + 68, sizeof(user_program));
    elf_test_put32(elf + 72, sizeof(user_program) + 4U);
    elf_test_put32(elf + 76, ELF32_SEGMENT_READ | ELF32_SEGMENT_EXECUTE);
    elf_test_put32(elf + 80, 1);
    memcpy(elf + 84, user_program, sizeof(user_program));

    x86_address_space *space = x86_address_space_create();
    if (!space)
        return false;

    elf32_image image;
    if (!elf32_load_image(elf, sizeof(elf), space, &image)) {
        x86_address_space_destroy(space);
        return false;
    }

    void *stack_physical = phys_page_alloc_below(PHYS_DIRECT_MAP_LIMIT);
    if (!stack_physical) {
        x86_address_space_destroy(space);
        return false;
    }
    memset(phys_to_virt(stack_physical), 0, PAGE_SIZE);
    if (!x86_address_space_map_user_page_flags(
            space, stack_physical, (void *)(uintptr_t)0xBFFFE000U, true)) {
        phys_page_free(stack_physical);
        x86_address_space_destroy(space);
        return false;
    }

    if (!x86_address_space_activate(space)) {
        x86_address_space_destroy(space);
        return false;
    }

    volatile const u8 *loaded = (volatile const u8 *)(uintptr_t)image.entry;
    bool image_valid = loaded[0] == 0xB8 && loaded[5] == 0xBB &&
                       loaded[10] == 0xCD && loaded[11] == 0x80;
    for (u32 i = sizeof(user_program); i < sizeof(user_program) + 4U; ++i)
        image_valid = image_valid && loaded[i] == 0;

    user_exit_seen = false;
    user_exit_code = -999;
    if (image_valid)
        x86_enter_user_mode((void *)(uintptr_t)image.entry,
                            (void *)(uintptr_t)0xBFFFF000U);

    bool switched_back = x86_address_space_activate(0);
    if (!switched_back)
        return false;

    bool exited = user_exit_seen && user_exit_code == 42;
    x86_address_space_destroy(space);
    return image_valid && exited;
}

void angos_x86_main(const tosaithe_loader_data *loader_data)
{
    serial_init();

    if (!x86_init_foundation(loader_data)) {
        serial_write("ANGOS X86 FOUNDATION FAIL\r\n");
        return;
    }

    serial_write("ANGOS X86 FOUNDATION PASS\r\n");
    if (!x86_elf32_address_space_test()) {
        serial_write("ANGOS X86 RING 3 PROGRAM FAIL\r\n");
        return;
    }
    serial_write("ANGOS X86 RING 3 PROGRAM PASS\r\n");
    __asm__ volatile("sti" ::: "memory");
    u64 start = arch_timer_ticks();
    unsigned int remaining = 10000000;

    while (remaining-- && arch_timer_ticks() - start < 10)
        __asm__ volatile("pause");

    __asm__ volatile("cli" ::: "memory");
    if (arch_timer_ticks() - start < 10) {
        serial_write("ANGOS X86 TIMER FAIL\r\n");
        return;
    }

    serial_write("ANGOS X86 TIMER PASS\r\n");
}
