#include <types.h>
#include "scheduler_core.h"

u32 scheduler_find_next(const u8 *states, u32 capacity, u32 current, u8 ready_state) {
    if (!states || capacity == 0 || current >= capacity)
        return capacity;

    for (u32 offset = 1; offset <= capacity; ++offset) {
        u32 index = (current + offset) % capacity;
        if (states[index] == ready_state)
            return index;
    }

    return capacity;
}
