#ifndef ANGOS_ARCH_IRQ_H
#define ANGOS_ARCH_IRQ_H

#include <types.h>

typedef void (*arch_irq_handler)(void);

bool arch_irq_register(u8 irq, arch_irq_handler handler);
__attribute__((no_caller_saved_registers)) void arch_irq_dispatch(u8 irq);

#endif
