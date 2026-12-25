#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <arch/x86/init.h>
#include <arch/x86/gdt.h>
#include <arch/x86/idt.h>
#include <arch/x86/pit.h>
#include <memory.h>
#include "paging.h"

bool x86_init_foundation(const tosaithe_loader_data *loader_data)
{
    __asm__ volatile("cli" ::: "memory");

    if (!loader_data || loader_data->signature != TOSAITHE_LOADER_SIGNATURE ||
        !loader_data->kern_map ||
        !loader_data->kern_map_entries || !loader_data->memmap ||
        !loader_data->memmap_entries)
        return false;

    x86_gdt_init();
    x86_idt_init();
    phys_memory_init(loader_data);

    if (!x86_paging_init(loader_data))
        return false;

    init_malloc();
    return x86_pit_init();
}
