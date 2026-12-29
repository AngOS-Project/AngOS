#ifndef ANGOS_PROCESS_H
#define ANGOS_PROCESS_H

#include <types.h>

#define PROCESS_NAME_LENGTH 32U
#define PROCESS_ARGUMENT_MAX 16U
#define PROCESS_ARGUMENT_LENGTH 128U

typedef enum {
    PROCESS_RUNNING = 1,
    PROCESS_EXITED = 2,
    PROCESS_TERMINATED = 3
} process_state;

typedef struct {
    u64 id;
    u64 parent_id;
    u64 switches;
    size_t stack_size;
    process_state state;
    int exit_code;
    char name[PROCESS_NAME_LENGTH];
} process_info;

u64 process_current_id(void);
bool process_get_info(u64 id, process_info *info);
bool process_get_record(u32 index, process_info *info);
bool process_terminate(u64 id);
bool process_wait(u64 id, int *exit_code);
void process_task_finished(u64 id, int exit_code);
void process_task_terminated(u64 id);

u64 process_create_elf(const void *data, size_t length);
u64 process_create_vfs(const char *path);
u64 process_create_vfs_args(
    const char *path,
    u32 argument_count,
    const char *const *arguments
);

#endif
