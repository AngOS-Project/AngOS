#ifndef ANGOS_ARCH_TIMER_H
#define ANGOS_ARCH_TIMER_H

#include <types.h>

void arch_timer_init(void);
u64 arch_timer_ticks(void);
void arch_timer_wait(void);
void timer_sleep_ticks(u64 ticks);

#endif
