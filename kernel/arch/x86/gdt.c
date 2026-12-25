#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <types.h>
#include <arch/x86/gdt.h>

#define GDT_ENTRIES 5

typedef struct {
    u16 limit;
    u32 base;
} __attribute__((packed)) gdt_pointer;

typedef struct {
    u16 limit_low;
    u16 base_low;
    u8 base_middle;
    u8 access;
    u8 granularity;
    u8 base_high;
} __attribute__((packed)) gdt_entry;

_Static_assert(sizeof(gdt_entry) == 8, "Invalid x86 GDT entry size");

static gdt_entry gdt[GDT_ENTRIES] __attribute__((aligned(8)));
static gdt_pointer gdtr;

extern void x86_gdt_reload(void);

static void set_entry(u32 index, u8 access, u8 granularity)
{
    gdt[index] = (gdt_entry) {
        .limit_low = 0xFFFF,
        .base_low = 0,
        .base_middle = 0,
        .access = access,
        .granularity = granularity,
        .base_high = 0
    };
}

void x86_gdt_init(void)
{
    gdt[0] = (gdt_entry){0};
    set_entry(1, 0x9A, 0xCF);
    set_entry(2, 0x92, 0xCF);
    set_entry(3, 0xFA, 0xCF);
    set_entry(4, 0xF2, 0xCF);

    gdtr.limit = sizeof(gdt) - 1;
    gdtr.base = (u32)(uintptr_t)gdt;

    __asm__ volatile("lgdt (%0)" :: "r"(&gdtr) : "memory");
    x86_gdt_reload();
}
