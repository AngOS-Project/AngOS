#include <arch/interrupts.h>

arch_interrupt_state arch_interrupt_save(void) {
    u32 state;
    __asm__ volatile("pushfl; popl %0; cli" : "=r"(state) :: "memory");
    return (arch_interrupt_state)state;
}

void arch_interrupt_restore(arch_interrupt_state state) {
    if (state & (1ULL << 9))
        __asm__ volatile("sti" ::: "memory");
}
