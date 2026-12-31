#ifndef ANGOS_ARCH_X86_GDT_H
#define ANGOS_ARCH_X86_GDT_H

#include <types.h>

void x86_gdt_init(void);
void x86_tss_set_kernel_stack(u32 stack_top);

#endif
