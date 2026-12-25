#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <types.h>
#include <arch/x86/idt.h>
#include <arch/x86/pic.h>
#include <arch/irq.h>

#define IDT_ENTRIES 256
#define IRQ_BASE 0x20

typedef struct {
    u16 limit;
    u32 base;
} __attribute__((packed)) idt_pointer;

typedef struct {
    u16 offset_low;
    u16 selector;
    u8 reserved;
    u8 flags;
    u16 offset_high;
} __attribute__((packed)) idt_entry;

_Static_assert(sizeof(idt_pointer) == 6, "Invalid x86 IDT pointer size");
_Static_assert(sizeof(idt_entry) == 8, "Invalid x86 IDT entry size");

static idt_entry idt[IDT_ENTRIES];
static idt_pointer idtr;

__attribute__((interrupt))
static void unexpected_interrupt(void *frame)
{
    (void)frame;
    __asm__ volatile("cli" ::: "memory");
    for (;;)
        __asm__ volatile("hlt" ::: "memory");
}

__attribute__((interrupt))
static void unexpected_exception(void *frame, u32 error_code)
{
    (void)frame;
    (void)error_code;
    __asm__ volatile("cli" ::: "memory");
    for (;;)
        __asm__ volatile("hlt" ::: "memory");
}

__attribute__((interrupt))
static void irq0(void *frame)
{
    (void)frame;
    arch_irq_dispatch(0);
}

__attribute__((interrupt))
static void irq1(void *frame)
{
    (void)frame;
    arch_irq_dispatch(1);
}

__attribute__((interrupt))
static void irq2(void *frame)
{
    (void)frame;
    arch_irq_dispatch(2);
}

__attribute__((interrupt))
static void irq3(void *frame)
{
    (void)frame;
    arch_irq_dispatch(3);
}

__attribute__((interrupt))
static void irq4(void *frame)
{
    (void)frame;
    arch_irq_dispatch(4);
}

__attribute__((interrupt))
static void irq5(void *frame)
{
    (void)frame;
    arch_irq_dispatch(5);
}

__attribute__((interrupt))
static void irq6(void *frame)
{
    (void)frame;
    arch_irq_dispatch(6);
}

__attribute__((interrupt))
static void irq7(void *frame)
{
    (void)frame;
    arch_irq_dispatch(7);
}

__attribute__((interrupt))
static void irq8(void *frame)
{
    (void)frame;
    arch_irq_dispatch(8);
}

__attribute__((interrupt))
static void irq9(void *frame)
{
    (void)frame;
    arch_irq_dispatch(9);
}

__attribute__((interrupt))
static void irq10(void *frame)
{
    (void)frame;
    arch_irq_dispatch(10);
}

__attribute__((interrupt))
static void irq11(void *frame)
{
    (void)frame;
    arch_irq_dispatch(11);
}

__attribute__((interrupt))
static void irq12(void *frame)
{
    (void)frame;
    arch_irq_dispatch(12);
}

__attribute__((interrupt))
static void irq13(void *frame)
{
    (void)frame;
    arch_irq_dispatch(13);
}

__attribute__((interrupt))
static void irq14(void *frame)
{
    (void)frame;
    arch_irq_dispatch(14);
}

__attribute__((interrupt))
static void irq15(void *frame)
{
    (void)frame;
    arch_irq_dispatch(15);
}

static void (*const irq_handlers[16])(void *) = {
    irq0,
    irq1,
    irq2,
    irq3,
    irq4,
    irq5,
    irq6,
    irq7,
    irq8,
    irq9,
    irq10,
    irq11,
    irq12,
    irq13,
    irq14,
    irq15
};

void x86_idt_set_gate(u8 vector, void (*handler)(void), u8 flags)
{
    u32 address = (u32)(uintptr_t)handler;

    idt[vector] = (idt_entry) {
        .offset_low = address & 0xFFFF,
        .selector = 0x08,
        .reserved = 0,
        .flags = flags,
        .offset_high = address >> 16
    };
}

void x86_idt_init(void)
{
    __asm__ volatile("cli" ::: "memory");

    for (u32 vector = 0; vector < IDT_ENTRIES; ++vector)
        x86_idt_set_gate((u8)vector, (void (*)(void))unexpected_interrupt, 0x8E);

    static const u8 error_code_vectors[] = {
        8, 10, 11, 12, 13, 14, 17, 21, 29, 30
    };

    for (u32 i = 0; i < sizeof(error_code_vectors); ++i)
        x86_idt_set_gate(error_code_vectors[i],
                         (void (*)(void))unexpected_exception, 0x8E);

    for (u32 irq = 0; irq < 16; ++irq)
        x86_idt_set_gate((u8)(IRQ_BASE + irq), (void (*)(void))irq_handlers[irq], 0x8E);

    remappic(IRQ_BASE, IRQ_BASE + 8);
    for (u8 irq = 0; irq < 16; ++irq)
        maskirq(irq);

    idtr.limit = sizeof(idt) - 1;
    idtr.base = (u32)(uintptr_t)idt;
    __asm__ volatile("lidt (%0)" :: "r"(&idtr) : "memory");
}
