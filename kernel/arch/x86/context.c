#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <arch/context.h>

arch_stack_pointer arch_context_init(void *stack, size_t stack_size, void (*entry)(void)) {
    arch_stack_pointer top = ((arch_stack_pointer)stack + stack_size) & ~(arch_stack_pointer)15;
    arch_stack_pointer *saved = (arch_stack_pointer *)(top - 2 * sizeof(arch_stack_pointer));
    saved[1] = 0;
    saved[0] = (arch_stack_pointer)entry;
    --saved;
    *--saved = 0;
    *--saved = 0;
    *--saved = 0;
    *--saved = 0;
    return (arch_stack_pointer)saved;
}
