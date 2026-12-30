#include <types.h>
#include <string.h>
#include <stdlib.h>
#include <task.h>
#include <syscall.h>
#include <arch/x86/io.h>
#include <memory/paging.h>
#include <terminal.h>
#include <vfs.h>
#include <process.h>
#include <keyboard.h>

#define EFER 0xC0000080
#define STAR 0xC0000081
#define LSTAR 0xC0000082
#define SFMASK 0xC0000084
#define SYSCALL_USER_LIMIT 0x0000800000000000ULL
#define SYSCALL_HANDLE_MAX 128U
#define SYSCALL_IO_MAX 65536U
#define SYSCALL_FD_BASE 3U

typedef struct {
    bool used;
    bool directory;
    u64 owner;
    union {
        vfs_file *file;
        vfs_directory *directory_handle;
    } handle;
} syscall_handle;

static u8 syscall_stacks[TASK_MAX_COUNT][16384] __attribute__((aligned(16), used));
static u64 syscall_user_rsp_slots[TASK_MAX_COUNT];
u64 syscall_user_rsp;
static u64 syscall_stack_top;
static bool syscall_ready;
static bool console_write_seen;
static u64 console_input_owner;
void syscall_console_set_input_owner(u64 owner) { console_input_owner = owner; }
static syscall_handle syscall_handles[SYSCALL_HANDLE_MAX];

static bool syscall_user_range(u64 address, u64 length, bool writable) {
    if (!length)
        return true;
    if (address < 0x10000ULL || address >= SYSCALL_USER_LIMIT ||
        length > SYSCALL_USER_LIMIT - address)
        return false;

    u64 last = address + length - 1;
    u64 page = address & ~(u64)(PAGE_SIZE - 1);
    u64 last_page = last & ~(u64)(PAGE_SIZE - 1);
    for (;;) {
        if (!paging_query_user((void *)page, writable))
            return false;
        if (page == last_page)
            return true;
        page += PAGE_SIZE;
    }
}

static bool syscall_copy_from_user(void *destination, u64 source, size_t length) {
    if (!destination || !syscall_user_range(source, length, false))
        return false;
    memcpy(destination, (const void *)source, length);
    return true;
}

static bool syscall_copy_to_user(u64 destination, const void *source, size_t length) {
    if (!source || !syscall_user_range(destination, length, true))
        return false;
    memcpy((void *)destination, source, length);
    return true;
}

static bool syscall_copy_user_argument(
    char output[PROCESS_ARGUMENT_LENGTH],
    u64 address
) {
    if (!output || address < 0x10000ULL ||
        address >= SYSCALL_USER_LIMIT)
        return false;

    for (u32 i = 0; i < PROCESS_ARGUMENT_LENGTH; ++i) {
        u64 current = address + i;
        if (current >= SYSCALL_USER_LIMIT ||
            !paging_query_user((void *)current, false))
            return false;
        output[i] = *(const char *)current;
        if (!output[i])
            return true;
    }
    return false;
}

static bool syscall_copy_user_string(char output[VFS_PATH_MAX], u64 address) {
    if (!output || address < 0x10000ULL ||
        address >= SYSCALL_USER_LIMIT)
        return false;

    for (u32 i = 0; i < VFS_PATH_MAX; ++i) {
        u64 current = address + i;
        if (current >= SYSCALL_USER_LIMIT ||
            !paging_query_user((void *)current, false))
            return false;
        output[i] = *(const char *)current;
        if (!output[i])
            return i != 0;
    }
    return false;
}

static int syscall_handle_reserve(u64 owner) {
    for (u32 i = 0; i < SYSCALL_HANDLE_MAX; ++i) {
        if (!syscall_handles[i].used) {
            memset(&syscall_handles[i], 0, sizeof(syscall_handles[i]));
            syscall_handles[i].used = true;
            syscall_handles[i].owner = owner;
            return (int)(i + SYSCALL_FD_BASE);
        }
    }
    return -1;
}

static syscall_handle *syscall_handle_find(u64 owner, u64 descriptor) {
    if (descriptor < SYSCALL_FD_BASE ||
        descriptor - SYSCALL_FD_BASE >= SYSCALL_HANDLE_MAX)
        return 0;
    syscall_handle *handle =
        &syscall_handles[descriptor - SYSCALL_FD_BASE];
    return handle->used && handle->owner == owner ? handle : 0;
}

static int syscall_handle_release(u64 owner, u64 descriptor) {
    syscall_handle *handle = syscall_handle_find(owner, descriptor);
    if (!handle)
        return -1;
    int result = handle->directory
        ? vfs_closedir(handle->handle.directory_handle)
        : vfs_close(handle->handle.file);
    memset(handle, 0, sizeof(*handle));
    return result;
}

static u64 syscall_open_file(u64 owner, const char *path, u32 flags) {
    int descriptor = syscall_handle_reserve(owner);
    if (descriptor < 0)
        return (u64)-1;
    vfs_file *file = vfs_open(path, flags);
    if (!file) {
        memset(&syscall_handles[descriptor - SYSCALL_FD_BASE], 0,
               sizeof(syscall_handle));
        return (u64)-1;
    }
    syscall_handle *handle =
        &syscall_handles[descriptor - SYSCALL_FD_BASE];
    handle->handle.file = file;
    return (u64)descriptor;
}

static u64 syscall_open_directory(u64 owner, const char *path) {
    int descriptor = syscall_handle_reserve(owner);
    if (descriptor < 0)
        return (u64)-1;
    vfs_directory *directory = vfs_opendir(path);
    if (!directory) {
        memset(&syscall_handles[descriptor - SYSCALL_FD_BASE], 0,
               sizeof(syscall_handle));
        return (u64)-1;
    }
    syscall_handle *handle =
        &syscall_handles[descriptor - SYSCALL_FD_BASE];
    handle->directory = true;
    handle->handle.directory_handle = directory;
    return (u64)descriptor;
}

void syscall_task_context_switch(u32 previous, u32 next) {
    if (previous >= TASK_MAX_COUNT || next >= TASK_MAX_COUNT || previous == next)
        return;
    syscall_user_rsp_slots[previous] = syscall_user_rsp;
    syscall_user_rsp = syscall_user_rsp_slots[next];
    syscall_stack_top = (u64)&syscall_stacks[next][sizeof(syscall_stacks[next])];
}

void syscall_task_cleanup(u64 owner) {
    if (!owner)
        return;
    for (u32 i = 0; i < SYSCALL_HANDLE_MAX; ++i) {
        syscall_handle *handle = &syscall_handles[i];
        if (!handle->used || handle->owner != owner)
            continue;
        if (handle->directory)
            vfs_closedir(handle->handle.directory_handle);
        else
            vfs_close(handle->handle.file);
        memset(handle, 0, sizeof(*handle));
    }
}

u64 syscall_dispatch(u64 number, u64 arg1, u64 arg2, u64 arg3) {
    u64 owner = task_current_id();

    switch (number) {
    case ANGOS_SYSCALL_GET_TASK_ID:
        return owner;
    case ANGOS_SYSCALL_EXIT:
        if (owner != 0)
            task_exit_with_code((int)arg1);
        return (u64)-1;
    case ANGOS_SYSCALL_WRITE: {
        char message[129];
        if (arg2 == 0 || arg2 > sizeof(message) - 1 ||
            !syscall_copy_from_user(message, arg1, (size_t)arg2))
            return (u64)-1;
        message[arg2] = '\0';
        terminal_write(message);
        console_write_seen = true;
        return arg2;
    }
    case ANGOS_SYSCALL_CONSOLE_READ: {
        if (!owner || owner != console_input_owner || !arg2 || arg2 > 128 ||
            !syscall_user_range(arg1, arg2, true)) return (u64)-1;
        char input[128];
        size_t count = 0;
        while (count < arg2 && keyboard_has_char()) input[count++] = keyboard_getchar();
        return !count || syscall_copy_to_user(arg1, input, count) ? count : (u64)-1;
    }
    case ANGOS_SYSCALL_OPEN: {
        char path[VFS_PATH_MAX];
        if (arg2 > 0xFFFFFFFFULL ||
            !syscall_copy_user_string(path, arg1))
            return (u64)-1;
        return syscall_open_file(owner, path, (u32)arg2);
    }
    case ANGOS_SYSCALL_CLOSE:
        return syscall_handle_release(owner, arg1) == 0 ? 0 : (u64)-1;
    case ANGOS_SYSCALL_READ: {
        syscall_handle *handle = syscall_handle_find(owner, arg1);
        if (!handle || handle->directory || !arg3 ||
            arg3 > SYSCALL_IO_MAX ||
            !syscall_user_range(arg2, arg3, true))
            return (u64)-1;
        u8 *buffer = malloc((size_t)arg3);
        if (!buffer)
            return (u64)-1;
        size_t count = vfs_read(handle->handle.file, buffer, (size_t)arg3);
        bool copied = count <= arg3 &&
            (!count || syscall_copy_to_user(arg2, buffer, count));
        free(buffer);
        return copied && count <= arg3 ? count : (u64)-1;
    }
    case ANGOS_SYSCALL_FILE_WRITE: {
        syscall_handle *handle = syscall_handle_find(owner, arg1);
        if (!handle || handle->directory || !arg3 ||
            arg3 > SYSCALL_IO_MAX ||
            !syscall_user_range(arg2, arg3, false))
            return (u64)-1;
        u8 *buffer = malloc((size_t)arg3);
        if (!buffer)
            return (u64)-1;
        bool copied = syscall_copy_from_user(buffer, arg2, (size_t)arg3);
        size_t count = copied
            ? vfs_write(handle->handle.file, buffer, (size_t)arg3) : 0;
        free(buffer);
        return copied && count <= arg3 ? count : (u64)-1;
    }
    case ANGOS_SYSCALL_SEEK: {
        syscall_handle *handle = syscall_handle_find(owner, arg1);
        if (!handle || handle->directory || arg3 > 2)
            return (u64)-1;
        return vfs_seek(handle->handle.file, (long long)arg2, (u32)arg3) == 0
            ? 0 : (u64)-1;
    }
    case ANGOS_SYSCALL_STAT: {
        char path[VFS_PATH_MAX];
        vfs_node_info info;
        if (!syscall_copy_user_string(path, arg1) ||
            !syscall_user_range(arg2, sizeof(info), true) ||
            !vfs_stat(path, &info) ||
            !syscall_copy_to_user(arg2, &info, sizeof(info)))
            return (u64)-1;
        return 0;
    }
    case ANGOS_SYSCALL_OPENDIR: {
        char path[VFS_PATH_MAX];
        if (!syscall_copy_user_string(path, arg1))
            return (u64)-1;
        return syscall_open_directory(owner, path);
    }
    case ANGOS_SYSCALL_READDIR: {
        syscall_handle *handle = syscall_handle_find(owner, arg1);
        vfs_dir_entry entry;
        if (!handle || !handle->directory ||
            !syscall_user_range(arg2, sizeof(entry), true))
            return (u64)-1;
        int result = vfs_readdir(handle->handle.directory_handle, &entry);
        if (result > 0 && !syscall_copy_to_user(arg2, &entry, sizeof(entry)))
            return (u64)-1;
        return (u64)(long long)result;
    }
    case ANGOS_SYSCALL_REMOVE:
    case ANGOS_SYSCALL_MKDIR:
    case ANGOS_SYSCALL_RMDIR: {
        char path[VFS_PATH_MAX];
        if (!syscall_copy_user_string(path, arg1))
            return (u64)-1;
        int result = number == ANGOS_SYSCALL_REMOVE ? vfs_remove(path) :
            number == ANGOS_SYSCALL_MKDIR ? vfs_mkdir(path) : vfs_rmdir(path);
        return result == 0 ? 0 : (u64)-1;
    }
    case ANGOS_SYSCALL_RENAME: {
        char path[VFS_PATH_MAX];
        char new_name[VFS_PATH_MAX];
        if (!syscall_copy_user_string(path, arg1) ||
            !syscall_copy_user_string(new_name, arg2) ||
            vfs_rename(path, new_name) != 0)
            return (u64)-1;
        return 0;
    }
    case ANGOS_SYSCALL_EXEC: {
        char path[VFS_PATH_MAX];
        char argument_storage[PROCESS_ARGUMENT_MAX][PROCESS_ARGUMENT_LENGTH];
        const char *arguments[PROCESS_ARGUMENT_MAX];
        if (!syscall_copy_user_string(path, arg1))
            return (u64)-1;

        u32 count = 0;
        if (arg2) {
            for (u32 i = 0; i < PROCESS_ARGUMENT_MAX; ++i) {
                u64 pointer_address = arg2 + (u64)i * sizeof(u64);
                u64 argument_address = 0;
                if (pointer_address < arg2 ||
                    !syscall_copy_from_user(
                        &argument_address, pointer_address, sizeof(argument_address)))
                    return (u64)-1;
                if (!argument_address)
                    break;
                if (!syscall_copy_user_argument(
                    argument_storage[i], argument_address))
                    return (u64)-1;
                arguments[i] = argument_storage[i];
                ++count;
            }
            if (count == PROCESS_ARGUMENT_MAX) {
                u64 terminator = 1;
                u64 pointer_address = arg2 +
                    (u64)PROCESS_ARGUMENT_MAX * sizeof(u64);
                if (pointer_address < arg2 ||
                    !syscall_copy_from_user(
                        &terminator, pointer_address, sizeof(terminator)) || terminator)
                    return (u64)-1;
            }
        }

        u64 process_id = process_create_vfs_args(
            path, count, count ? arguments : 0);
        return process_id ? process_id : (u64)-1;
    }
    case ANGOS_SYSCALL_YIELD:
        task_yield();
        return 0;
    case ANGOS_SYSCALL_PROCESS_INFO: {
        process_info info;
        if (!syscall_user_range(arg2, sizeof(info), true) ||
            !process_get_info(arg1, &info) ||
            (owner != 0 && info.parent_id != owner) ||
            !syscall_copy_to_user(arg2, &info, sizeof(info)))
            return (u64)-1;
        return 0;
    }
    case ANGOS_SYSCALL_PROCESS_TERMINATE:
        return process_terminate(arg1) ? 0 : (u64)-1;
    case ANGOS_SYSCALL_PROCESS_WAIT: {
        int exit_code = 0;
        if (!syscall_user_range(arg2, sizeof(exit_code), true) ||
            !process_wait(arg1, &exit_code) ||
            !syscall_copy_to_user(arg2, &exit_code, sizeof(exit_code)))
            return (u64)-1;
        return 0;
    }
    default:
        return (u64)-1;
    }
}

__asm__(
    ".global sys_handler\n"
    "sys_handler:\n"
    "mov %rsp, syscall_user_rsp(%rip)\n"
    "mov syscall_stack_top(%rip), %rsp\n"
    "pushq $0x23\n"
    "push syscall_user_rsp(%rip)\n"
    "and $0x8D5, %r11\n"
    "or $0x202, %r11\n"
    "push %r11\n"
    "pushq $0x2B\n"
    "push %rcx\n"
    "push %rbx\n"
    "push %rbp\n"
    "push %r12\n"
    "push %r13\n"
    "push %r14\n"
    "push %r15\n"
    "push %rdi\n"
    "push %rsi\n"
    "push %rdx\n"
    "push %r8\n"
    "push %r9\n"
    "push %r10\n"
    "mov %rsi, %rdx\n"
    "mov %rdi, %rsi\n"
    "mov 24(%rsp), %rcx\n"
    "mov %rax, %rdi\n"
    "cld\n"
    "call syscall_dispatch\n"
    "pop %r10\n"
    "pop %r9\n"
    "pop %r8\n"
    "pop %rdx\n"
    "pop %rsi\n"
    "pop %rdi\n"
    "pop %r15\n"
    "pop %r14\n"
    "pop %r13\n"
    "pop %r12\n"
    "pop %rbp\n"
    "pop %rbx\n"
    "iretq\n"
);

bool init_syscall(void) {
    syscall_ready = false;
    console_write_seen = false;
    console_input_owner = 0;
    memset(syscall_handles, 0, sizeof(syscall_handles));
    memset(syscall_user_rsp_slots, 0, sizeof(syscall_user_rsp_slots));
    syscall_user_rsp = 0;
    syscall_stack_top = (u64)&syscall_stacks[0][sizeof(syscall_stacks[0])];
    if (!paging_enable_nx())
        return false;
    wrmsr(SFMASK, (1ULL << 8) | (1ULL << 9) | (1ULL << 10) | (1ULL << 14) | (1ULL << 18));
    wrmsr(STAR, 0x0018000800000000ULL);
    wrmsr(LSTAR, (u64)sys_handler);
    wrmsr(EFER, rdmsr(EFER) | 1);
    syscall_ready = true;
    return true;
}

bool syscall_console_write_seen(void) {
    return console_write_seen;
}

static bool user_address(u64 address) {
    return address && address < SYSCALL_USER_LIMIT;
}

__attribute__((naked, noreturn))
static void userspace_return(u64 rip __attribute__((unused)), u64 rsp __attribute__((unused))) {
    __asm__ volatile(
        "mov $0x23, %ax\n"
        "mov %ax, %ds\n"
        "mov %ax, %es\n"
        "pushq $0x23\n"
        "push %rsi\n"
        "pushq $0x202\n"
        "pushq $0x2B\n"
        "push %rdi\n"
        "iretq\n"
    );
}

void enter_userspace(void *rip, void *rsp) {
    if (!syscall_ready || !user_address((u64)rip) || !user_address((u64)rsp) ||
        !paging_query_user_code(rip) ||
        !paging_query_user((void *)((u64)rsp - 1), true))
        return;
    userspace_return((u64)rip, (u64)rsp);
}
