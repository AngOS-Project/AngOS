#include <types.h>
#include <string.h>
#include <stdlib.h>
#include <memory.h>
#include <memory/paging.h>
#include <task.h>
#include <elf64.h>
#include <process.h>
#include <syscall.h>
#include <arch/interrupts.h>
#include <vfs.h>

#define PROCESS_MAX_COUNT 32U
#define PROCESS_STACK_PAGES 8U
#define PROCESS_STACK_TOP (ELF64_USER_LIMIT - 0x10000ULL)
#define PROCESS_PHYSICAL_LIMIT 0x100000000ULL
#define PROCESS_RECORD_COUNT 64U

typedef struct {
    bool used;
    bool waited;
    bool orphaned;
    process_info info;
} process_record;

static process_record process_records[PROCESS_RECORD_COUNT];

typedef struct {
    bool used;
    u64 task_id;
    u64 entry;
    u64 stack;
} process_context;

static process_context process_contexts[PROCESS_MAX_COUNT];

static process_record *process_record_acquire(void) {
    for (u32 i = 0; i < PROCESS_RECORD_COUNT; ++i) {
        if (!process_records[i].used ||
            (process_records[i].info.state != PROCESS_RUNNING &&
             process_records[i].waited)) {
            memset(&process_records[i], 0, sizeof(process_records[i]));
            process_records[i].used = true;
            return &process_records[i];
        }
    }
    return 0;
}

u64 process_current_id(void) {
    return task_current_id();
}

bool process_get_record(u32 index, process_info *info) {
    if (index >= PROCESS_RECORD_COUNT || !info ||
        !process_records[index].used)
        return false;
    *info = process_records[index].info;
    task_info task;
    if (info->state == PROCESS_RUNNING && task_get_info(info->id, &task)) {
        info->switches = task.switches;
        info->stack_size = task.stack_size;
    }
    return true;
}

bool process_get_info(u64 id, process_info *info) {
    if (!id || !info)
        return false;
    for (u32 i = 0; i < PROCESS_RECORD_COUNT; ++i) {
        if (process_records[i].used && process_records[i].info.id == id)
            return process_get_record(i, info);
    }
    return false;
}

static void process_record_finish(
    u64 id,
    process_state state,
    int exit_code
) {
    if (!id)
        return;
    for (u32 i = 0; i < PROCESS_RECORD_COUNT; ++i) {
        process_record *record = &process_records[i];
        if (!record->used || record->info.id != id ||
            record->info.state != PROCESS_RUNNING)
            continue;
        record->info.state = state;
        record->info.exit_code = exit_code;
        if (record->orphaned)
            record->waited = true;
        task_unblock(record->info.parent_id);
        for (u32 child = 0; child < PROCESS_RECORD_COUNT; ++child) {
            process_record *child_record = &process_records[child];
            if (child_record->used && child_record->info.parent_id == id) {
                child_record->info.parent_id = 0;
                child_record->orphaned = true;
                if (child_record->info.state != PROCESS_RUNNING)
                    child_record->waited = true;
            }
        }
        return;
    }
}

void process_task_finished(u64 id, int exit_code) {
    process_record_finish(id, PROCESS_EXITED, exit_code);
}

void process_task_terminated(u64 id) {
    for (u32 i = 0; i < PROCESS_MAX_COUNT; ++i) {
        if (process_contexts[i].used && process_contexts[i].task_id == id) {
            process_contexts[i].used = false;
            break;
        }
    }
    process_record_finish(id, PROCESS_TERMINATED, -1);
}

bool process_terminate(u64 id) {
    process_info info;
    if (!process_get_info(id, &info) || info.state != PROCESS_RUNNING ||
        info.parent_id != task_current_id())
        return false;
    if (id == task_current_id()) {
        process_task_terminated(id);
        task_exit_with_code(-1);
        return true;
    }
    return task_cancel(id);
}

bool process_wait(u64 id, int *exit_code) {
    if (!id || !exit_code || id == task_current_id())
        return false;

    process_record *record = 0;
    for (u32 i = 0; i < PROCESS_RECORD_COUNT; ++i) {
        if (process_records[i].used && process_records[i].info.id == id) {
            record = &process_records[i];
            break;
        }
    }
    if (!record || record->waited ||
        record->info.parent_id != task_current_id())
        return false;

    while (record->info.state == PROCESS_RUNNING) {
        if (!task_block(task_current_id()))
            return false;
    }

    *exit_code = record->info.exit_code;
    record->waited = true;
    return true;
}

static process_context *process_context_acquire(void) {
    for (u32 i = 0; i < PROCESS_MAX_COUNT; ++i) {
        if (!process_contexts[i].used) {
            process_contexts[i].used = true;
            return &process_contexts[i];
        }
    }
    return 0;
}

#ifndef ANGOS_PROCESS_TEST
static void process_enter(void *argument) {
    process_context *context = argument;
    u64 entry = context->entry;
    u64 stack = context->stack;
    context->used = false;
    enter_userspace((void *)entry, (void *)stack);
    task_exit_with_code(-1);
}

static bool process_load_segment(
    const u8 *data,
    const elf64_segment *segment
) {
    u64 start = segment->virtual_address & ~(u64)(PAGE_SIZE - 1);
    u64 end = segment->virtual_address + segment->memory_size;
    u64 limit = (end + PAGE_SIZE - 1) & ~(u64)(PAGE_SIZE - 1);
    u64 flags = FLAG_PRESENT | FLAG_US;

    if (segment->flags & ELF64_SEGMENT_WRITE)
        flags |= FLAG_RW;
    if (!(segment->flags & ELF64_SEGMENT_EXECUTE))
        flags |= FLAG_NX;

    for (u64 page = start; page < limit; page += PAGE_SIZE) {
        void *physical = phys_page_alloc_below(PROCESS_PHYSICAL_LIMIT);
        if (!physical)
            return false;

        memset(physical, 0, PAGE_SIZE);
        if (!map_page_flags(physical, (void *)page, flags)) {
            phys_page_free(physical);
            return false;
        }

        u64 copy_start = page > segment->virtual_address
            ? page : segment->virtual_address;
        u64 file_end = segment->virtual_address + segment->file_size;
        u64 copy_end = page + PAGE_SIZE < file_end
            ? page + PAGE_SIZE : file_end;

        if (copy_start < copy_end) {
            u64 source_offset = segment->file_offset +
                (copy_start - segment->virtual_address);
            u64 target_offset = copy_start - page;
            memcpy(
                (u8 *)physical + target_offset,
                data + source_offset,
                (size_t)(copy_end - copy_start)
            );
        }
    }

    return true;
}

static bool process_create_stack(
    u64 *stack_pointer,
    u32 argument_count,
    const char *const *arguments
) {
    u64 stack_start = PROCESS_STACK_TOP -
        PROCESS_STACK_PAGES * PAGE_SIZE;

    for (u64 page = stack_start; page < PROCESS_STACK_TOP; page += PAGE_SIZE) {
        void *physical = phys_page_alloc_below(PROCESS_PHYSICAL_LIMIT);
        if (!physical)
            return false;

        memset(physical, 0, PAGE_SIZE);
        if (!map_user_page(physical, (void *)page)) {
            phys_page_free(physical);
            return false;
        }
    }

    u64 cursor = PROCESS_STACK_TOP;
    u64 argument_addresses[PROCESS_ARGUMENT_MAX];

    for (u32 i = argument_count; i > 0; --i) {
        u32 index = i - 1;
        size_t length = 0;
        while (length < PROCESS_ARGUMENT_LENGTH && arguments[index][length])
            ++length;
        if (length == PROCESS_ARGUMENT_LENGTH)
            return false;
        ++length;
        if (cursor < stack_start + length)
            return false;
        cursor -= length;
        memcpy((void *)cursor, arguments[index], length);
        argument_addresses[index] = cursor;
    }

    cursor &= ~(u64)15U;
    u64 table_size = ((u64)argument_count + 3U) * sizeof(u64);
    if (cursor < stack_start + table_size)
        return false;

    u64 initial_stack = (cursor - table_size) & ~(u64)15U;
    u64 *table = (u64 *)initial_stack;
    table[0] = argument_count;
    for (u32 i = 0; i < argument_count; ++i)
        table[i + 1] = argument_addresses[i];
    table[argument_count + 1] = 0;
    table[argument_count + 2] = 0;

    *stack_pointer = initial_stack;
    return true;
}

static u64 process_create_elf_internal(
    const void *data_ptr,
    size_t length,
    u32 argument_count,
    const char *const *arguments
) {
    if (!data_ptr || !length || argument_count > PROCESS_ARGUMENT_MAX ||
        (argument_count && !arguments) || !paging_enable_nx())
        return 0;

    for (u32 i = 0; i < argument_count; ++i) {
        if (!arguments[i])
            return 0;
        u32 length = 0;
        while (length < PROCESS_ARGUMENT_LENGTH && arguments[i][length])
            ++length;
        if (length == PROCESS_ARGUMENT_LENGTH)
            return 0;
    }

    elf64_image image;
    if (elf64_validate(data_ptr, length, &image) != ELF64_OK ||
        image.image_end > PROCESS_STACK_TOP - PROCESS_STACK_PAGES * PAGE_SIZE)
        return 0;

    process_context *context = process_context_acquire();
    if (!context)
        return 0;

    struct table *previous_root = paging_active_address_space();
    if (!previous_root ||
        !paging_activate_address_space(paging_kernel_address_space())) {
        context->used = false;
        return 0;
    }

    struct table *root = paging_create_address_space();
    if (!root) {
        paging_activate_address_space(previous_root);
        context->used = false;
        return 0;
    }

    bool loaded = paging_activate_address_space(root);
    if (loaded) {
        for (u32 i = 0; i < image.segment_count; ++i) {
            if (!process_load_segment(data_ptr, &image.segments[i])) {
                loaded = false;
                break;
            }
        }
    }

    u64 stack_pointer = 0;
    if (loaded)
        loaded = process_create_stack(
            &stack_pointer, argument_count, arguments);
    if (loaded)
        loaded = paging_query_user_code((void *)image.entry);

    if (!paging_activate_address_space(previous_root)) {
        for (;;)
            arch_halt();
    }

    if (!loaded) {
        paging_destroy_address_space(root);
        context->used = false;
        return 0;
    }

    process_record *record = process_record_acquire();
    if (!record) {
        paging_destroy_address_space(root);
        context->used = false;
        return 0;
    }

    context->entry = image.entry;
    context->stack = stack_pointer;

    u64 id = task_create(process_enter, context, 0);
    if (!id) {
        paging_destroy_address_space(root);
        context->used = false;
        record->used = false;
        return 0;
    }

    context->task_id = id;
    if (!task_set_address_space(id, root)) {
        task_cancel(id);
        paging_destroy_address_space(root);
        context->used = false;
        record->used = false;
        return 0;
    }

    task_info task;
    memset(&record->info, 0, sizeof(record->info));
    record->info.id = id;
    record->info.parent_id = task_current_id();
    record->info.state = PROCESS_RUNNING;
    if (task_get_info(id, &task)) {
        record->info.switches = task.switches;
        record->info.stack_size = task.stack_size;
    }
    return id;
}

u64 process_create_elf(const void *data, size_t length) {
    return process_create_elf_internal(data, length, 0, 0);
}

u64 process_create_vfs_args(
    const char *path,
    u32 argument_count,
    const char *const *arguments
) {
    if (argument_count > PROCESS_ARGUMENT_MAX ||
        (argument_count && !arguments))
        return 0;

    vfs_node_info info;
    if (!path || !vfs_stat(path, &info) ||
        info.type != VFS_NODE_FILE || !info.size ||
        info.size > 64U * 1024U * 1024U)
        return 0;

    vfs_file *file = vfs_open(path, VFS_OPEN_READ);
    if (!file)
        return 0;

    u8 *image = malloc((size_t)info.size);
    if (!image) {
        vfs_close(file);
        return 0;
    }

    size_t loaded = 0;
    while (loaded < (size_t)info.size) {
        size_t remaining = (size_t)info.size - loaded;
        size_t count = vfs_read(file, image + loaded, remaining);
        if (!count || count > remaining)
            break;
        loaded += count;
    }

    bool closed = vfs_close(file) == 0;
    u64 process_id = 0;
    if (closed && loaded == (size_t)info.size)
        process_id = process_create_elf_internal(
            image, loaded, argument_count, arguments);

    if (process_id) {
        const char *name = path;
        for (const char *p = path; *p; ++p) {
            if (*p == '/' || *p == '\\')
                name = p + 1;
        }
        for (u32 i = 0; i < PROCESS_RECORD_COUNT; ++i) {
            if (process_records[i].used &&
                process_records[i].info.id == process_id) {
                u32 n = 0;
                while (name[n] && n + 1 < PROCESS_NAME_LENGTH) {
                    process_records[i].info.name[n] = name[n];
                    ++n;
                }
                process_records[i].info.name[n] = '\0';
                break;
            }
        }
    }

    free(image);
    return process_id;
}

u64 process_create_vfs(const char *path) {
    return process_create_vfs_args(path, 0, 0);
}

#endif

#ifdef ANGOS_PROCESS_TEST
bool process_test_reserve_context(u64 id) {
    process_context *context = process_context_acquire();
    if (!context)
        return false;
    context->task_id = id;
    return true;
}

u64 process_test_register(
    u64 id,
    u64 parent_id,
    process_state state,
    int exit_code
) {
    process_record *record = process_record_acquire();
    if (!record)
        return 0;

    record->info.id = id;
    record->info.parent_id = parent_id;
    record->info.state = state;
    record->info.exit_code = exit_code;
    return id;
}
#endif
