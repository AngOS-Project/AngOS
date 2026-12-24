#ifndef ANGOS_TASK_H
#define ANGOS_TASK_H

#include <types.h>

#define TASK_MAX_COUNT 64U
#define TASK_DEFAULT_STACK_SIZE (16U * 1024U)
#define TASK_MIN_STACK_SIZE 4096U
#define TASK_MAX_STACK_SIZE (1024U * 1024U)

typedef enum {
    TASK_UNUSED = 0,
    TASK_READY = 1,
    TASK_RUNNING = 2,
    TASK_BLOCKED = 3,
    TASK_FINISHED = 4
} task_state;

struct table;

typedef void (*task_entry)(void *argument);

typedef struct {
    u64 id;
    task_state state;
    u64 switches;
    size_t stack_size;
} task_info;

bool task_init(void);
u64 task_create(task_entry entry, void *argument, size_t stack_size);
bool task_yield(void);
bool task_set_address_space(u64 id, struct table *root);
bool task_cancel(u64 id);
bool task_block(u64 id);
bool task_unblock(u64 id);
void task_exit(void);
void task_exit_with_code(int exit_code);
u32 task_count(void);
u64 task_current_id(void);
bool task_get_info(u64 id, task_info *info);

#endif
