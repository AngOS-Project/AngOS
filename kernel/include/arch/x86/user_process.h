#ifndef ANGOS_X86_USER_PROCESS_H
#define ANGOS_X86_USER_PROCESS_H

#include <types.h>

#define X86_USER_PROCESS_MAX 8U

typedef enum {
    X86_USER_PROCESS_UNUSED = 0,
    X86_USER_PROCESS_READY = 1,
    X86_USER_PROCESS_RUNNING = 2,
    X86_USER_PROCESS_EXITED = 3
} x86_user_process_state;

u32 x86_user_process_create_elf(const void *data, size_t length);
bool x86_user_process_run(void);
bool x86_user_process_get_exit_code(u32 id, int *exit_code);
u32 x86_user_process_count(void);

#endif
