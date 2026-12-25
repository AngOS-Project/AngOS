#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <arch/x86/init.h>
#include <arch/x86/io.h>
#include <arch/timer.h>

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
    if (!x86_init_foundation(loader_data)) {
        serial_write("ANGOS X86 FOUNDATION FAIL\r\n");
        return;
    }

    serial_write("ANGOS X86 FOUNDATION PASS\r\n");
    __asm__ volatile("sti" ::: "memory");
    timer_sleep_ticks(10);
    __asm__ volatile("cli" ::: "memory");
    serial_write("ANGOS X86 TIMER PASS\r\n");
}
