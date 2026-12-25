#ifndef ANGOS_ARCH_X86_PIC_H
#define ANGOS_ARCH_X86_PIC_H

#include <types.h>

__attribute__((no_caller_saved_registers)) void piceoi(bool isslave);
void remappic(u8 master, u8 slave);
void maskirq(u8 irq);
void unmaskirq(u8 irq);

#endif
