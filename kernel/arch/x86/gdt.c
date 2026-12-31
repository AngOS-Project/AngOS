#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <types.h>
#include <arch/x86/gdt.h>
#include <string.h>

#define GDT_ENTRIES 6
#define X86_KERNEL_DATA_SELECTOR 0x10U
#define X86_TSS_SELECTOR 0x28U
#define X86_RING0_STACK_SIZE (16U * 1024U)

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

typedef struct __attribute__((packed)) {
    u16 previous_task, reserved0;
    u32 esp0;
    u16 ss0, reserved1;
    u32 esp1;
    u16 ss1, reserved2;
    u32 esp2;
    u16 ss2, reserved3;
    u32 cr3, eip, eflags, eax, ecx, edx, ebx, esp, ebp, esi, edi;
    u16 es, reserved4;
    u16 cs, reserved5;
    u16 ss, reserved6;
    u16 ds, reserved7;
    u16 fs, reserved8;
    u16 gs, reserved9;
    u16 ldt, reserved10;
    u16 trap;
    u16 iomap_base;
} x86_tss;

_Static_assert(sizeof(x86_tss) == 104, "Invalid IA-32 TSS size");

static x86_tss tss;
static u8 ring0_stack[X86_RING0_STACK_SIZE] __attribute__((aligned(16)));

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

static void set_tss_descriptor(void)
{
    u32 base = (u32)(uintptr_t)&tss;
    u32 limit = sizeof(tss) - 1U;
    gdt[5] = (gdt_entry) {
        .limit_low = (u16)limit,
        .base_low = (u16)base,
        .base_middle = (u8)(base >> 16),
        .access = 0x89,
        .granularity = (u8)((limit >> 16) & 0x0F),
        .base_high = (u8)(base >> 24)
    };
}

void x86_tss_set_kernel_stack(u32 stack_top)
{
    tss.esp0 = stack_top ? stack_top :
        (u32)(uintptr_t)(ring0_stack + sizeof(ring0_stack));
}

void x86_gdt_init(void)
{
    gdt[0] = (gdt_entry){0};
    set_entry(1, 0x9A, 0xCF);
    set_entry(2, 0x92, 0xCF);
    set_entry(3, 0xFA, 0xCF);
    set_entry(4, 0xF2, 0xCF);

    memset(&tss, 0, sizeof(tss));
    tss.ss0 = X86_KERNEL_DATA_SELECTOR;
    tss.esp0 = (u32)(uintptr_t)(ring0_stack + sizeof(ring0_stack));
    tss.iomap_base = sizeof(tss);
    set_tss_descriptor();

    gdtr.limit = sizeof(gdt) - 1;
    gdtr.base = (u32)(uintptr_t)gdt;

    __asm__ volatile("lgdt (%0)" :: "r"(&gdtr) : "memory");
    x86_gdt_reload();

    u16 selector = X86_TSS_SELECTOR;
    __asm__ volatile("ltr %0" :: "r"(selector) : "memory");
}
