#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <arch/x86/init.h>
#include <arch/x86/io.h>
#include <arch/timer.h>

static void serial_init(void)
{
    outb(0x3F9, 0);
    outb(0x3FB, 0x80);
    outb(0x3F8, 3);
    outb(0x3F9, 0);
    outb(0x3FB, 3);
    outb(0x3FA, 0xC7);
    outb(0x3FC, 0x0B);
}

static void serial_write(const char *message)
{
    while (*message) {
        unsigned int timeout = 100000;
        while (timeout-- && !(inb(0x3FD) & 0x20))
            ;
        if (inb(0x3FD) & 0x20)
            outb(0x3F8, (unsigned char)*message);
        ++message;
    }
}

void angos_x86_main(const tosaithe_loader_data *loader_data)
{
    serial_init();

    if (!x86_init_foundation(loader_data)) {
        serial_write("ANGOS X86 FOUNDATION FAIL\r\n");
        return;
    }

    serial_write("ANGOS X86 FOUNDATION PASS\r\n");
    __asm__ volatile("sti" ::: "memory");
    u64 start = arch_timer_ticks();
    unsigned int remaining = 10000000;

    while (remaining-- && arch_timer_ticks() - start < 10)
        __asm__ volatile("pause");

    __asm__ volatile("cli" ::: "memory");
    if (arch_timer_ticks() - start < 10) {
        serial_write("ANGOS X86 TIMER FAIL\r\n");
        return;
    }

    serial_write("ANGOS X86 TIMER PASS\r\n");
}
