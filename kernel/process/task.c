#include <types.h>
#include <stdlib.h>
#include <string.h>
#include <task.h>
#include <syscall.h>
#include <process.h>
#include <memory/paging.h>
#include "scheduler_core.h"

typedef struct {
    u64 id;
    task_state state;
    u64 switches;
    u64 rflags;
    u64 stack_pointer;
    void *stack_allocation;
    size_t stack_size;
    task_entry entry;
    void *argument;
    struct table *address_space;
} task_record;

static task_record task_table[TASK_MAX_COUNT];
static u32 current_task;
static u64 next_task_id = 1;
static bool task_system_ready;

extern void task_context_switch(u64 *old_stack_pointer, u64 new_stack_pointer);

static u64 task_read_flags(void) {
    u64 flags;
    __asm__ volatile("pushfq; pop %0" : "=r"(flags));
    return flags;
}

static void task_restore_flags(u64 flags) {
    __asm__ volatile("push %0; popfq" :: "r"(flags) : "memory", "cc");
}

static void task_reap_finished(void) {
    for (u32 i = 0; i < TASK_MAX_COUNT; ++i) {
        task_record *task = &task_table[i];

        if (i == current_task || task->state != TASK_FINISHED)
            continue;

        if (task->address_space &&
            task->address_space != paging_kernel_address_space() &&
            !paging_destroy_address_space(task->address_space))
            continue;
        if (task->stack_allocation)
            free(task->stack_allocation);

        memset(task, 0, sizeof(*task));
    }
}

static u32 task_pick_next(void) {
    u8 states[TASK_MAX_COUNT];

    for (u32 i = 0; i < TASK_MAX_COUNT; ++i)
        states[i] = (u8)task_table[i].state;

    return scheduler_find_next(
        states,
        TASK_MAX_COUNT,
        current_task,
        TASK_READY
    );
}

static bool task_switch(bool requeue_current) {
    u32 previous = current_task;
    task_record *old_task = &task_table[previous];
    old_task->rflags = task_read_flags();

    if (requeue_current && old_task->state == TASK_RUNNING)
        old_task->state = TASK_READY;

    u32 next = task_pick_next();

    if (next >= TASK_MAX_COUNT || next == previous) {
        if (old_task->state == TASK_READY)
            old_task->state = TASK_RUNNING;
        return false;
    }

    task_record *next_task = &task_table[next];
    struct table *root = next_task->address_space ? next_task->address_space : paging_kernel_address_space();
    if (!paging_activate_address_space(root)) {
        if (old_task->state == TASK_READY)
            old_task->state = TASK_RUNNING;
        return false;
    }

    next_task->state = TASK_RUNNING;
    ++next_task->switches;
    current_task = next;
    syscall_task_context_switch(previous, next);

    task_context_switch(&old_task->stack_pointer, next_task->stack_pointer);
    task_reap_finished();
    task_restore_flags(task_table[current_task].rflags);
    return true;
}

static void task_bootstrap(void) {
    task_reap_finished();
    task_record *task = &task_table[current_task];
    task_entry entry = task->entry;
    void *argument = task->argument;
    u64 flags = task->rflags;
    task_restore_flags(flags);

    if (entry)
        entry(argument);

    task_exit();
}

bool task_init(void) {
    memset(task_table, 0, sizeof(task_table));
    task_table[0].id = 0;
    task_table[0].state = TASK_RUNNING;
    task_table[0].switches = 1;
    current_task = 0;
    next_task_id = 1;
    task_system_ready = true;
    return true;
}

u64 task_create(task_entry entry, void *argument, size_t stack_size) {
    if (!task_system_ready || !entry)
        return 0;

    if (stack_size == 0)
        stack_size = TASK_DEFAULT_STACK_SIZE;

    if (stack_size < TASK_MIN_STACK_SIZE ||
        stack_size > TASK_MAX_STACK_SIZE ||
        (u64)stack_size > ~(u64)0 - 32U)
        return 0;

    stack_size = (stack_size + 15U) & ~(size_t)15U;
    task_reap_finished();

    u32 slot = TASK_MAX_COUNT;
    for (u32 i = 1; i < TASK_MAX_COUNT; ++i) {
        if (task_table[i].state == TASK_UNUSED) {
            slot = i;
            break;
        }
    }

    if (slot == TASK_MAX_COUNT || next_task_id == 0)
        return 0;

    void *stack = malloc(stack_size);
    if (!stack)
        return 0;

    u64 top = ((u64)stack + stack_size) & ~(u64)15U;
    top -= sizeof(u64);
    u64 *saved = (u64 *)top;

    *--saved = (u64)task_bootstrap;
    *--saved = 0;
    *--saved = 0;
    *--saved = 0;
    *--saved = 0;
    *--saved = 0;
    *--saved = 0;

    task_record *task = &task_table[slot];
    memset(task, 0, sizeof(*task));
    task->id = next_task_id++;
    task->state = TASK_READY;
    task->rflags = task_read_flags();
    task->stack_pointer = (u64)saved;
    task->stack_allocation = stack;
    task->stack_size = stack_size;
    task->entry = entry;
    task->argument = argument;

    return task->id;
}

bool task_yield(void) {
    if (!task_system_ready)
        return false;

    return task_switch(true);
}

bool task_block(u64 id) {
    if (!task_system_ready)
        return false;

    for (u32 i = 0; i < TASK_MAX_COUNT; ++i) {
        task_record *task = &task_table[i];

        if (task->id != id || task->state == TASK_UNUSED ||
            task->state == TASK_FINISHED)
            continue;

        if (i != current_task) {
            task->state = TASK_BLOCKED;
            return true;
        }

        task->state = TASK_BLOCKED;
        if (!task_switch(false)) {
            task->state = TASK_RUNNING;
            return false;
        }

        return true;
    }

    return false;
}

bool task_unblock(u64 id) {
    if (!task_system_ready)
        return false;

    for (u32 i = 0; i < TASK_MAX_COUNT; ++i) {
        task_record *task = &task_table[i];

        if (task->id == id && task->state == TASK_BLOCKED) {
            task->state = TASK_READY;
            return true;
        }
    }

    return false;
}

void task_exit_with_code(int exit_code) {
    if (!task_system_ready || current_task == 0) {
        for (;;)
            __asm__ volatile("cli; hlt");
    }

    syscall_task_cleanup(task_table[current_task].id);
    process_task_finished(task_table[current_task].id, exit_code);
    task_table[current_task].state = TASK_FINISHED;

    if (!task_switch(false)) {
        for (;;)
            __asm__ volatile("cli; hlt");
    }

    for (;;)
        __asm__ volatile("cli; hlt");
}

void task_exit(void) {
    task_exit_with_code(0);
}

u32 task_count(void) {
    u32 count = 0;

    for (u32 i = 0; i < TASK_MAX_COUNT; ++i) {
        task_state state = task_table[i].state;
        if (state == TASK_READY || state == TASK_RUNNING || state == TASK_BLOCKED)
            ++count;
    }

    return count;
}

u64 task_current_id(void) {
    if (!task_system_ready)
        return 0;

    return task_table[current_task].id;
}

bool task_get_info(u64 id, task_info *info) {
    if (!task_system_ready || !info)
        return false;

    for (u32 i = 0; i < TASK_MAX_COUNT; ++i) {
        task_record *task = &task_table[i];
        if (task->state == TASK_UNUSED || task->id != id)
            continue;

        info->id = task->id;
        info->state = task->state;
        info->switches = task->switches;
        info->stack_size = task->stack_size;
        return true;
    }

    return false;
}

bool task_cancel(u64 id) {
    if (!task_system_ready || id == 0)
        return false;

    for (u32 i = 1; i < TASK_MAX_COUNT; ++i) {
        task_record *task = &task_table[i];
        if (task->id != id ||
            (task->state != TASK_READY && task->state != TASK_BLOCKED))
            continue;

        syscall_task_cleanup(task->id);
        process_task_terminated(task->id);
        task->state = TASK_FINISHED;
        task_reap_finished();
        return task_table[i].state == TASK_UNUSED;
    }

    return false;
}

bool task_set_address_space(u64 id, struct table *root) {
    if (!root || root == paging_kernel_address_space() ||
        ((u64)root & (PAGE_SIZE - 1)) || !find_physaddr(root))
        return false;

    for (u32 i = 1; i < TASK_MAX_COUNT; ++i) {
        if (task_table[i].address_space == root)
            return false;
    }

    for (u32 i = 1; i < TASK_MAX_COUNT; ++i) {
        task_record *task = &task_table[i];
        if (task->id == id && task->state == TASK_READY && !task->address_space) {
            task->address_space = root;
            return true;
        }
    }
    return false;
}
