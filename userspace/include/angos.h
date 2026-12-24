#ifndef ANGOS_USER_H
#define ANGOS_USER_H
#include <stddef.h>
#include <stdint.h>
_Noreturn void ang_exit(int status);
long ang_write(const void *data, size_t length);
uint64_t ang_task_id(void);
size_t ang_strlen(const char *s);
int ang_puts(const char *s);
#endif
