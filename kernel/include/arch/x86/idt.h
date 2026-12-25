#ifndef ANGOS_ARCH_X86_IDT_H
#define ANGOS_ARCH_X86_IDT_H

#include <types.h>

void x86_idt_set_gate(u8 vector, void (*handler)(void), u8 flags);
void x86_idt_init(void);

#endif
