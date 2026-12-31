#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <types.h>
#include <arch/x86/idt.h>
#include <arch/x86/pic.h>
#include <arch/x86/io.h>
#include <arch/irq.h>

#define IDT_ENTRIES 256
#define IRQ_BASE 0x20
#define X86_USER_SYSCALL_VECTOR 0x80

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

extern void x86_user_syscall_entry(void);

typedef struct {
    u32 eip;
    u32 cs;
    u32 eflags;
} exception_frame;

static const char *const exception_names[32] = {
    "Divide error", "Debug", "Non-maskable interrupt", "Breakpoint",
    "Overflow", "Bound range exceeded", "Invalid opcode", "Device not available",
    "Double fault", "Coprocessor segment overrun", "Invalid TSS",
    "Segment not present", "Stack-segment fault", "General protection fault",
    "Page fault", "Reserved", "x87 floating-point exception", "Alignment check",
    "Machine check", "SIMD floating-point exception", "Virtualization exception",
    "Control protection exception", "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved", "Hypervisor injection exception",
    "VMM communication exception", "Security exception", "Reserved"
};

static void panic_char(char c)
{
    for (u32 i = 0; i < 10000; ++i) {
        if (inb(0x3FD) & 0x20) {
            outb(0x3F8, (u8)c);
            return;
        }
    }
}

static void panic_text(const char *s)
{
    while (*s)
        panic_char(*s++);
}

static void panic_hex(u32 value)
{
    static const char digits[] = "0123456789ABCDEF";
    panic_text("0x");
    for (int shift = 28; shift >= 0; shift -= 4)
        panic_char(digits[(value >> shift) & 15]);
}

static void panic_field(const char *name, u32 value)
{
    panic_text(name);
    panic_hex(value);
    panic_text("\r\n");
}

__attribute__((noreturn))
static void exception_panic(const exception_frame *frame, u32 vector,
                            bool has_error, u32 error, u32 fault_address)
{
    __asm__ volatile("cli" ::: "memory");
    panic_text("\r\nANGOS x86 exception: ");
    panic_text(exception_names[vector]);
    panic_text("\r\n");
    panic_field("Vector: ", vector);
    panic_field("EIP: ", frame->eip);
    panic_field("CS: ", frame->cs);
    panic_field("EFLAGS: ", frame->eflags);
    if (has_error)
        panic_field("Error code: ", error);
    if (vector == 14)
        panic_field("CR2: ", fault_address);
    for (;;)
        __asm__ volatile("cli; hlt" ::: "memory");
}

#define EXCEPTION_NO_ERROR(n) \
    __attribute__((interrupt)) static void exception_##n(exception_frame *frame) \
    { exception_panic(frame, n, false, 0, 0); }

#define EXCEPTION_ERROR(n) \
    __attribute__((interrupt)) static void exception_##n(exception_frame *frame, u32 error) \
    { exception_panic(frame, n, true, error, 0); }

EXCEPTION_NO_ERROR(0)
EXCEPTION_NO_ERROR(1)
EXCEPTION_NO_ERROR(2)
EXCEPTION_NO_ERROR(3)
EXCEPTION_NO_ERROR(4)
EXCEPTION_NO_ERROR(5)
EXCEPTION_NO_ERROR(6)
EXCEPTION_NO_ERROR(7)
EXCEPTION_ERROR(8)
EXCEPTION_NO_ERROR(9)
EXCEPTION_ERROR(10)
EXCEPTION_ERROR(11)
EXCEPTION_ERROR(12)
EXCEPTION_ERROR(13)

__attribute__((interrupt))
static void exception_14(exception_frame *frame, u32 error)
{
    u32 address;
    __asm__ volatile("mov %%cr2, %0" : "=r"(address));
    exception_panic(frame, 14, true, error, address);
}

EXCEPTION_NO_ERROR(15)
EXCEPTION_NO_ERROR(16)
EXCEPTION_ERROR(17)
EXCEPTION_NO_ERROR(18)
EXCEPTION_NO_ERROR(19)
EXCEPTION_NO_ERROR(20)
EXCEPTION_ERROR(21)
EXCEPTION_NO_ERROR(22)
EXCEPTION_NO_ERROR(23)
EXCEPTION_NO_ERROR(24)
EXCEPTION_NO_ERROR(25)
EXCEPTION_NO_ERROR(26)
EXCEPTION_NO_ERROR(27)
EXCEPTION_NO_ERROR(28)
EXCEPTION_ERROR(29)
EXCEPTION_ERROR(30)
EXCEPTION_NO_ERROR(31)

static void (*const exception_handlers[32])(void) = {
    (void (*)(void))exception_0, (void (*)(void))exception_1, (void (*)(void))exception_2, (void (*)(void))exception_3,
    (void (*)(void))exception_4, (void (*)(void))exception_5, (void (*)(void))exception_6, (void (*)(void))exception_7,
    (void (*)(void))exception_8, (void (*)(void))exception_9, (void (*)(void))exception_10, (void (*)(void))exception_11,
    (void (*)(void))exception_12, (void (*)(void))exception_13, (void (*)(void))exception_14, (void (*)(void))exception_15,
    (void (*)(void))exception_16, (void (*)(void))exception_17, (void (*)(void))exception_18, (void (*)(void))exception_19,
    (void (*)(void))exception_20, (void (*)(void))exception_21, (void (*)(void))exception_22, (void (*)(void))exception_23,
    (void (*)(void))exception_24, (void (*)(void))exception_25, (void (*)(void))exception_26, (void (*)(void))exception_27,
    (void (*)(void))exception_28, (void (*)(void))exception_29, (void (*)(void))exception_30, (void (*)(void))exception_31
};

__attribute__((interrupt))
static void unexpected_interrupt(void *frame)
{
    (void)frame;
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

    for (u32 vector = 0; vector < 32; ++vector)
        x86_idt_set_gate((u8)vector, exception_handlers[vector], 0x8E);

    for (u32 irq = 0; irq < 16; ++irq)
        x86_idt_set_gate((u8)(IRQ_BASE + irq), (void (*)(void))irq_handlers[irq], 0x8E);

    /* Present 32-bit interrupt gate callable from Ring 3. */
    x86_idt_set_gate(X86_USER_SYSCALL_VECTOR, x86_user_syscall_entry, 0xEE);

    remappic(IRQ_BASE, IRQ_BASE + 8);
    for (u8 irq = 0; irq < 16; ++irq)
        maskirq(irq);

    idtr.limit = sizeof(idt) - 1;
    idtr.base = (u32)(uintptr_t)idt;
    __asm__ volatile("lidt (%0)" :: "r"(&idtr) : "memory");
}
