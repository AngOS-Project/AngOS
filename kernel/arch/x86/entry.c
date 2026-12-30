#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <arch/x86/init.h>
#include <arch/x86/io.h>
#include <arch/timer.h>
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

static bool x86_paging_mappings_test(const tosaithe_loader_data *loader_data)
{
    if (!loader_data || !loader_data->kern_map || !loader_data->kern_map_entries)
        return false;

    for (u32 i = 0; i < loader_data->kern_map_entries; ++i) {
        const tsbp_kernel_mapping *mapping = &loader_data->kern_map[i];
        u64 length = (u64)mapping->length;
        if (!length)
            return false;

        for (u64 offset = 0; offset < length; offset += 4096U) {
            u64 virtual_address = (u64)mapping->base_virt + offset;
            u64 physical_address = (u64)mapping->base_phys + offset;
            void *translated = x86_paging_find_physaddr(
                (const void *)(uintptr_t)virtual_address
            );
            if ((u64)(uintptr_t)translated != physical_address)
                return false;
        }

        u64 last_offset = length - 1U;
        void *last_translated = x86_paging_find_physaddr(
            (const void *)(uintptr_t)((u64)mapping->base_virt + last_offset)
        );
        if ((u64)(uintptr_t)last_translated !=
            (u64)mapping->base_phys + last_offset)
            return false;
    }

    return true;
}

void angos_x86_main(const tosaithe_loader_data *loader_data)
{
    serial_init();

    if (!x86_init_foundation(loader_data)) {
        serial_write("ANGOS X86 FOUNDATION FAIL\r\n");
        return;
    }

    serial_write("ANGOS X86 FOUNDATION PASS\r\n");
    if (!x86_paging_mappings_test(loader_data)) {
        serial_write("ANGOS X86 PAGING FAIL\r\n");
        return;
    }

    serial_write("ANGOS X86 PAGING PASS\r\n");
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
