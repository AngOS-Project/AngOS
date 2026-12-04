#include <types.h>
#include "scheduler_core.h"

int main(void) {
    u8 states[] = {2, 1, 3, 1, 4, 1};
    u8 wrapped[] = {1, 0, 3, 0, 4, 0};

    if (scheduler_find_next(states, 6, 0, 1) != 1)
        return 1;

    if (scheduler_find_next(wrapped, 6, 3, 1) != 0)
        return 2;

    if (scheduler_find_next(states, 6, 1, 3) != 2)
        return 3;

    if (scheduler_find_next(states, 6, 4, 1) != 5)
        return 4;

    if (scheduler_find_next(states, 6, 0, 9) != 6)
        return 5;

    if (scheduler_find_next(0, 6, 0, 1) != 6)
        return 6;

    if (scheduler_find_next(states, 0, 0, 1) != 0)
        return 7;

    if (scheduler_find_next(states, 6, 6, 1) != 6)
        return 8;

    return 0;
}
