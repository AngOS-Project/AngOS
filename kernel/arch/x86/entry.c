#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <arch/x86/init.h>
#include <arch/x86/io.h>
#include <arch/timer.h>
#include <elf32.h>
#include <memory.h>
#include "paging.h"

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

static bool x86_elf32_address_space_test(void)
{
    u8 elf[88] = {0};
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
    elf_test_put32(elf + 68, 4);
    elf_test_put32(elf + 72, 8);
    elf_test_put32(elf + 76, ELF32_SEGMENT_READ | ELF32_SEGMENT_EXECUTE);
    elf_test_put32(elf + 80, 4);
    elf[84] = 0xA1;
    elf[85] = 0xB2;
    elf[86] = 0xC3;
    elf[87] = 0xD4;

    x86_address_space *space = x86_address_space_create();
    if (!space)
        return false;

    elf32_image image;
    if (!elf32_load_image(elf, sizeof(elf), space, &image)) {
        x86_address_space_destroy(space);
        return false;
    }

    if (!x86_address_space_activate(space)) {
        x86_address_space_destroy(space);
        return false;
    }

    volatile const u8 *loaded = (volatile const u8 *)(uintptr_t)image.entry;
    bool valid = loaded[0] == 0xA1 && loaded[1] == 0xB2 &&
                 loaded[2] == 0xC3 && loaded[3] == 0xD4 &&
                 loaded[4] == 0 && loaded[5] == 0 &&
                 loaded[6] == 0 && loaded[7] == 0;

    if (!x86_address_space_activate(0))
        return false;

    x86_address_space_destroy(space);
    return valid;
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
        serial_write("ANGOS X86 ELF32 ADDRESS SPACE FAIL\r\n");
        return;
    }
    serial_write("ANGOS X86 ELF32 ADDRESS SPACE PASS\r\n");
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
