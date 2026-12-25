#ifndef ANGOS_ARCH_INTERRUPTS_H
#define ANGOS_ARCH_INTERRUPTS_H

#include <types.h>

typedef u64 arch_interrupt_state;

arch_interrupt_state arch_interrupt_save(void);
void arch_interrupt_restore(arch_interrupt_state state);
u64 arch_flags_read(void);
void arch_flags_restore(u64 flags);
void arch_halt(void);

#endif
