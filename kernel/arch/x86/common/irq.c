#include <arch/irq.h>
#include <arch/interrupts.h>
#include <arch/x86/pic.h>

#define IRQ_COUNT 16

static arch_irq_handler handlers[IRQ_COUNT];

bool arch_irq_register(u8 irq, arch_irq_handler handler)
{
    if (irq >= IRQ_COUNT || !handler)
        return false;

    arch_interrupt_state state = arch_interrupt_save();
    if (handlers[irq]) {
        arch_interrupt_restore(state);
        return false;
    }

    handlers[irq] = handler;
    arch_interrupt_restore(state);
    return true;
}

void arch_irq_dispatch(u8 irq)
{
    if (irq >= IRQ_COUNT)
        return;

    if (irq == 7 && pic_irq_is_spurious(irq))
        return;

    if (irq == 15 && pic_irq_is_spurious(irq)) {
        piceoi(false);
        return;
    }

    arch_irq_handler handler = handlers[irq];
    if (handler)
        handler();

    piceoi(irq >= 8);
}
