#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <types.h>
#include <arch/timer.h>
#include <arch/x86/pit.h>
#include <arch/interrupts.h>
#include <arch/irq.h>
#include <arch/x86/pic.h>
#include <arch/x86/io.h>

#define PIT_CHANNEL0 0x40
#define PIT_COMMAND 0x43
#define PIT_FREQUENCY 1193180
#define TIMER_FREQUENCY 1000

static volatile u64 ticks;

static void timer_tick(void)
{
    ++ticks;
}

bool x86_pit_init(void)
{
    u32 divisor = PIT_FREQUENCY / TIMER_FREQUENCY;

    outb(PIT_COMMAND, 0x36);
    outb(PIT_CHANNEL0, divisor & 0xFF);
    outb(PIT_CHANNEL0, (divisor >> 8) & 0xFF);

    if (!arch_irq_register(0, timer_tick))
        return false;
    unmaskirq(0);
    return true;
}

void arch_timer_init(void)
{
    (void)x86_pit_init();
}

u64 arch_timer_ticks(void)
{
    arch_interrupt_state state = arch_interrupt_save();
    u64 current = ticks;
    arch_interrupt_restore(state);
    return current;
}

void arch_timer_wait(void)
{
    __asm__ volatile("sti; hlt" ::: "memory");
}
