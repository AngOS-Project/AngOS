#ifndef ANGOS_ARCH_CONTEXT_H
#define ANGOS_ARCH_CONTEXT_H

#include <types.h>

typedef uintptr_t arch_stack_pointer;

arch_stack_pointer arch_context_init(void *stack, size_t stack_size, void (*entry)(void));
void arch_context_switch(arch_stack_pointer *old_stack, arch_stack_pointer new_stack);

#endif
