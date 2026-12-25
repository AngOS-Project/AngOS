#if !defined(__x86_64__)
#error This file requires x86-64
#endif

#include <arch/interrupts.h>

arch_interrupt_state arch_interrupt_save(void) {
    arch_interrupt_state state;
    __asm__ volatile("pushfq; popq %0; cli" : "=r"(state) :: "memory");
    return state;
}

void arch_interrupt_restore(arch_interrupt_state state) {
    if (state & (1ULL << 9))
        __asm__ volatile("sti" ::: "memory");
}

u64 arch_flags_read(void) {
    u64 flags;
    __asm__ volatile("pushfq; popq %0" : "=r"(flags));
    return flags;
}

void arch_flags_restore(u64 flags) {
    __asm__ volatile("pushq %0; popfq" :: "r"(flags) : "memory", "cc");
}

void arch_halt(void) {
    __asm__ volatile("cli; hlt" ::: "memory");
}
