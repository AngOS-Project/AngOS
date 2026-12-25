#include <arch/x86/pic.h>

static u16 read_port;
static u16 write_port;
static u8 write_value;
static u8 isr_value;
static u32 write_calls;

u8 inb(u16 port)
{
    read_port = port;
    return isr_value;
}

__attribute__((no_caller_saved_registers))
void outb(u16 port, u8 value)
{
    write_port = port;
    write_value = value;
    ++write_calls;
}

void iowait(void)
{
}

int main(void)
{
    if (pic_irq_is_spurious(1) || write_calls)
        return 1;

    if (!pic_irq_is_spurious(7))
        return 2;
    if (write_port != 0x20 || read_port != 0x20 || write_value != 0x0B || write_calls != 1)
        return 3;

    isr_value = 0x80;
    if (pic_irq_is_spurious(7))
        return 4;

    isr_value = 0;
    if (!pic_irq_is_spurious(15))
        return 5;
    if (write_port != 0xA0 || read_port != 0xA0 || write_value != 0x0B || write_calls != 3)
        return 6;

    isr_value = 0x80;
    if (pic_irq_is_spurious(15))
        return 7;

    if (pic_irq_is_spurious(16) || write_calls != 4)
        return 8;

    return 0;
}
