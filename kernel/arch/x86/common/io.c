#include <arch/x86/io.h>

u8 inb(u16 port) {
    u8 value;
    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port) : "memory");
    return value;
}

__attribute__((no_caller_saved_registers)) void outb(u16 port, u8 value) {
    __asm__ volatile("outb %0, %1" :: "a"(value), "Nd"(port) : "memory");
}

u16 inw(u16 port) {
    u16 value;
    __asm__ volatile("inw %1, %0" : "=a"(value) : "Nd"(port) : "memory");
    return value;
}

void outw(u16 port, u16 value) {
    __asm__ volatile("outw %0, %1" :: "a"(value), "Nd"(port) : "memory");
}

u64 rdmsr(u32 msr) {
    u32 low;
    u32 high;
    __asm__ volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(msr));
    return ((u64)high << 32) | low;
}

void wrmsr(u32 msr, u64 value) {
    __asm__ volatile(
        "wrmsr"
        ::
        "a"((u32)value),
        "d"((u32)(value >> 32)),
        "c"(msr)
        : "memory"
    );
}

void iowait(void) {
    outb(0x80, 0x80);
}
