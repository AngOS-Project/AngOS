#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <types.h>
#include <arch/x86/io.h>
#include <diagnostics.h>

void diagnostics_init(void)
{
    outb(0x3F9, 0);
    outb(0x3FB, 0x80);
    outb(0x3F8, 3);
    outb(0x3F9, 0);
    outb(0x3FB, 3);
    outb(0x3FA, 0xC7);
    outb(0x3FC, 0x0B);
}

void diagnostics_log(const char *message)
{
    if (!message)
        return;

    diagnostics_init();
    while (*message) {
        while (!(inb(0x3FD) & 0x20))
            ;
        outb(0x3F8, (u8)*message++);
    }
    while (!(inb(0x3FD) & 0x20))
        ;
    outb(0x3F8, '\r');
    while (!(inb(0x3FD) & 0x20))
        ;
    outb(0x3F8, '\n');
}
