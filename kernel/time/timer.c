#include <arch/timer.h>
#include <arch/interrupts.h>

void timer_sleep_ticks(u64 ticks)
{
    if (!ticks)
        return;

    u64 flags = arch_flags_read();
    u64 start = arch_timer_ticks();

    while ((u64)(arch_timer_ticks() - start) < ticks)
        arch_timer_wait();

    arch_flags_restore(flags);
}
