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

u64 arch_flags_read(void) {
    u64 flags;
#if defined(__x86_64__)
    __asm__ volatile("pushfq; popq %0" : "=r"(flags));
#else
    u32 flags32;
    __asm__ volatile("pushfl; popl %0" : "=r"(flags32));
    flags = flags32;
#endif
    return flags;
}

void arch_flags_restore(u64 flags) {
#if defined(__x86_64__)
    __asm__ volatile("pushq %0; popfq" :: "r"(flags) : "memory", "cc");
#else
    u32 flags32 = (u32)flags;
    __asm__ volatile("pushl %0; popfl" :: "r"(flags32) : "memory", "cc");
#endif
}

void arch_halt(void) {
    __asm__ volatile("cli; hlt" ::: "memory");
}
