#ifndef ANGOS_ARCH_X86_64_IDT_H
#define ANGOS_ARCH_X86_64_IDT_H

#include <types.h>

void addirq(u8 entry, void *offset, u8 type);
void init_idt(void);

#endif
