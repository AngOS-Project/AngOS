#include <arch/irq.h>
#include <arch/interrupts.h>
#include <arch/x86/pic.h>

static arch_interrupt_state interrupt_state = 1ULL << 9;
static u32 handler_calls;
static u32 master_eoi_calls;
static u32 slave_eoi_calls;

arch_interrupt_state arch_interrupt_save(void)
{
    arch_interrupt_state previous = interrupt_state;
    interrupt_state &= ~(1ULL << 9);
    return previous;
}

void arch_interrupt_restore(arch_interrupt_state state)
{
    interrupt_state = state;
}

__attribute__((no_caller_saved_registers))
void piceoi(bool isslave)
{
    if (isslave)
        ++slave_eoi_calls;
    else
        ++master_eoi_calls;
}

static void test_handler(void)
{
    ++handler_calls;
}

int main(void)
{
    if (arch_irq_register(16, test_handler))
        return 1;
    if (arch_irq_register(1, 0))
        return 2;
    if (!arch_irq_register(1, test_handler))
        return 3;
    if (interrupt_state != (1ULL << 9))
        return 4;
    if (arch_irq_register(1, test_handler))
        return 5;

    arch_irq_dispatch(1);
    if (handler_calls != 1 || master_eoi_calls != 1 || slave_eoi_calls != 0)
        return 6;

    arch_irq_dispatch(10);
    if (handler_calls != 1 || master_eoi_calls != 1 || slave_eoi_calls != 1)
        return 7;

    if (!arch_irq_register(15, test_handler))
        return 8;
    arch_irq_dispatch(15);
    if (handler_calls != 2 || slave_eoi_calls != 2)
        return 9;

    u32 total_eoi = master_eoi_calls + slave_eoi_calls;
    arch_irq_dispatch(16);
    if (master_eoi_calls + slave_eoi_calls != total_eoi)
        return 10;

    interrupt_state = 0;
    if (!arch_irq_register(3, test_handler))
        return 11;
    if (interrupt_state != 0)
        return 12;
    if (arch_irq_register(3, test_handler))
        return 13;
    if (interrupt_state != 0)
        return 14;

    arch_irq_dispatch(3);
    if (handler_calls != 3 || master_eoi_calls != 2)
        return 15;

    return 0;
}
