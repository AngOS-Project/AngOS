#include <types.h>
#include <string.h>
#include <stdlib.h>
#include <memory.h>
#include <memory/paging.h>
#include <task.h>
#include <elf64.h>
#include <process.h>
#include <syscall.h>
#include <vfs.h>

#define PROCESS_MAX_COUNT 32U
#define PROCESS_STACK_PAGES 8U
#define PROCESS_STACK_TOP (ELF64_USER_LIMIT - 0x10000ULL)
#define PROCESS_PHYSICAL_LIMIT 0x100000000ULL

typedef struct {
    bool used;
    u64 entry;
    u64 stack;
} process_context;

static process_context process_contexts[PROCESS_MAX_COUNT];

static process_context *process_context_acquire(void) {
    for (u32 i = 0; i < PROCESS_MAX_COUNT; ++i) {
        if (!process_contexts[i].used) {
            process_contexts[i].used = true;
            return &process_contexts[i];
        }
    }
    return 0;
}

static void process_enter(void *argument) {
    process_context *context = argument;
    u64 entry = context->entry;
    u64 stack = context->stack;
    context->used = false;
    enter_userspace((void *)entry, (void *)stack);
    task_exit();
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

static bool process_create_stack(u64 *stack_pointer) {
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

    *stack_pointer = PROCESS_STACK_TOP & ~(u64)15U;
    return true;
}

u64 process_create_elf(const void *data_ptr, size_t length) {
    if (!data_ptr || !length || !paging_enable_nx())
        return 0;

    elf64_image image;
    if (elf64_validate(data_ptr, length, &image) != ELF64_OK ||
        image.image_end > PROCESS_STACK_TOP - PROCESS_STACK_PAGES * PAGE_SIZE)
        return 0;

    process_context *context = process_context_acquire();
    if (!context)
        return 0;

    struct table *root = paging_create_address_space();
    if (!root) {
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
        loaded = process_create_stack(&stack_pointer);
    if (loaded)
        loaded = paging_query_user_code((void *)image.entry);

    if (!paging_activate_address_space(paging_kernel_address_space())) {
        for (;;)
            __asm__ volatile("cli; hlt");
    }

    if (!loaded) {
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
        return 0;
    }

    if (!task_set_address_space(id, root)) {
        task_cancel(id);
        paging_destroy_address_space(root);
        context->used = false;
        return 0;
    }

    return id;
}

u64 process_create_vfs(const char *path) {
    vfs_node_info info;
    if (!path || !vfs_stat(path, &info) ||
        info.type != VFS_NODE_FILE || !info.size ||
        info.size > 32U * 1024U * 1024U ||
        info.size > (u64)(size_t)-1)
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
        process_id = process_create_elf(image, loaded);

    free(image);
    return process_id;
}
