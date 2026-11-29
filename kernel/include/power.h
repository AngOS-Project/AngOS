#ifndef ANGOS_POWER_H
#define ANGOS_POWER_H

#include <types.h>

void power_init(void *system_table);
bool power_available(void);
__attribute__((noreturn)) void system_powerdown(void);

#endif
