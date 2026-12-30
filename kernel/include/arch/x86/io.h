#ifndef ANGOS_ARCH_X86_IO_H
#define ANGOS_ARCH_X86_IO_H

#include <types.h>

u8 inb(u16 port);
__attribute__((no_caller_saved_registers)) void outb(u16 port, u8 value);
u16 inw(u16 port);
void outw(u16 port, u16 value);
u64 rdmsr(u32 msr);
void wrmsr(u32 msr, u64 value);
void iowait(void);

#endif
