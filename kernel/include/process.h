#ifndef ANGOS_PROCESS_H
#define ANGOS_PROCESS_H

#include <types.h>

u64 process_create_elf(const void *data, size_t length);
u64 process_create_vfs(const char *path);

#endif
