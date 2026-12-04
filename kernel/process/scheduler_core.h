#ifndef ANGOS_SCHEDULER_CORE_H
#define ANGOS_SCHEDULER_CORE_H

#include <types.h>

u32 scheduler_find_next(const u8 *states, u32 capacity, u32 current, u8 ready_state);

#endif
