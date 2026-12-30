#ifndef ANGOS_ARCH_X86_PIC_H
#define ANGOS_ARCH_X86_PIC_H

#include <types.h>

bool pic_irq_is_spurious(u8 irq);
__attribute__((no_caller_saved_registers)) void piceoi(bool isslave);
void remappic(u8 master, u8 slave);
void maskirq(u8 irq);
void unmaskirq(u8 irq);

#endif
