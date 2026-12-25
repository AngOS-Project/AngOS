#include <arch/timer.h>

void timer_sleep_ticks(u64 ticks)
{
    u64 start = arch_timer_ticks();

    while ((u64)(arch_timer_ticks() - start) < ticks)
        arch_timer_wait();
}
