#ifndef ANGOS_PROCESS_H
#define ANGOS_PROCESS_H

#include <types.h>

#define PROCESS_ARGUMENT_MAX 16U
#define PROCESS_ARGUMENT_LENGTH 128U

u64 process_create_elf(const void *data, size_t length);
u64 process_create_vfs(const char *path);
u64 process_create_vfs_args(
    const char *path,
    u32 argument_count,
    const char *const *arguments
);

#endif
