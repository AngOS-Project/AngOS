#ifndef ANGOS_ARCH_X86_64_IDT_H
#define ANGOS_ARCH_X86_64_IDT_H

#include <types.h>

void x86_64_idt_set_gate(u8 entry, void *offset, u8 type);
void x86_64_idt_init(void);

#endif
