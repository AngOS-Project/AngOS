#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <arch/interrupts.h>

arch_interrupt_state arch_interrupt_save(void) {
    u32 state;
    __asm__ volatile("pushfl; popl %0; cli" : "=r"(state) :: "memory");
    return state;
}

void arch_interrupt_restore(arch_interrupt_state state) {
    if (state & (1ULL << 9))
        __asm__ volatile("sti" ::: "memory");
}

u64 arch_flags_read(void) {
    u32 flags;
    __asm__ volatile("pushfl; popl %0" : "=r"(flags));
    return flags;
}

void arch_flags_restore(u64 flags) {
    u32 state = (u32)flags;
    __asm__ volatile("pushl %0; popfl" :: "r"(state) : "memory", "cc");
}

void arch_halt(void) {
    __asm__ volatile("cli; hlt" ::: "memory");
}
