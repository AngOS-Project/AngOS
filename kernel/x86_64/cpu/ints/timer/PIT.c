#include <types.h>
#include <arch/x86_64/idt.h>
#include <arch/x86/pic.h>
#include <arch/x86/io.h>

#define CHAN0 0x40
#define CMD   0x43
#define HZ    1000

volatile u64 timerticks = 0;

__attribute__((interrupt))
static void pitirq(void *frame)
{
    (void)frame;

    ++timerticks;
    piceoi(false);
}

void init_timer(void)
{
    u32 div = 1193180 / HZ;

    outb(CMD, 0x36);
    outb(CHAN0, div & 0xFF);
    outb(CHAN0, (div >> 8) & 0xFF);

    x86_64_idt_set_gate(0x20, pitirq, 0x8E);
    unmaskirq(0);
}

void sleep(unsigned long ticks)
{
    u64 end = timerticks + ticks;

    while ((long long)(timerticks - end) < 0)
        __asm__ volatile("hlt");
}