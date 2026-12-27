#include <assert.h>
#include <string.h>
#include <types.h>
#include <syscall.h>
#include <process.h>
#include <vfs.h>
#include <memory/paging.h>

static u8 user_memory[4096] __attribute__((aligned(4096)));
static u64 current_task = 42;
static u32 file_closes;
static u32 directory_closes;
static char written_data[32];
static char terminal_data[160];
static int requested_exit_code;
static const char *keys;
bool keyboard_has_char(void) { return keys && *keys; }
char keyboard_getchar(void) { return *keys++; }

bool process_get_info(u64 id, process_info *info) {
    if (id != 77 || !info)
        return false;
    memset(info, 0, sizeof(*info));
    info->id = 77;
    info->parent_id = 42;
    info->state = PROCESS_RUNNING;
    info->stack_size = 16384;
    return true;
}

bool process_terminate(u64 id) {
    return id == 77 && current_task == 42;
}

bool process_wait(u64 id, int *exit_code) {
    if (id != 77 || current_task != 42 || !exit_code)
        return false;
    *exit_code = 9;
    return true;
}

u64 process_create_vfs_args(
    const char *path,
    u32 argument_count,
    const char *const *arguments
) {
    assert(strcmp(path, "/vol/A/program.elf") == 0);
    assert(argument_count == 2);
    assert(strcmp(arguments[0], "program") == 0);
    assert(strcmp(arguments[1], "argument") == 0);
    return 77;
}

bool task_yield(void) {
    return true;
}

u64 task_current_id(void) {
    return current_task;
}

void task_exit(void) {
    assert(0);
}

void task_exit_with_code(int exit_code) {
    requested_exit_code = exit_code;
}

bool paging_query_user(void *address, bool writable) {
    (void)writable;
    u64 value = (u64)address;
    u64 start = (u64)user_memory;
    return value >= start && value < start + sizeof(user_memory);
}

bool paging_query_user_code(void *address) {
    return paging_query_user(address, false);
}

bool paging_enable_nx(void) {
    return true;
}

void wrmsr(u32 msr, u64 value) {
    (void)msr;
    (void)value;
}

u64 rdmsr(u32 msr) {
    (void)msr;
    return 0;
}

void terminal_write(const char *message) {
    strncpy(terminal_data, message, sizeof(terminal_data) - 1);
}

vfs_file *vfs_open(const char *path, u32 flags) {
    assert(strcmp(path, "/vol/A/sample.txt") == 0);
    assert(flags == (VFS_OPEN_READ | VFS_OPEN_WRITE));
    return (vfs_file *)0x1000;
}

size_t vfs_read(vfs_file *file, void *buffer, size_t size) {
    assert(file == (vfs_file *)0x1000);
    size_t count = size < 3 ? size : 3;
    memcpy(buffer, "abc", count);
    return count;
}

size_t vfs_write(vfs_file *file, const void *buffer, size_t size) {
    assert(file == (vfs_file *)0x1000);
    size_t count = size < sizeof(written_data) - 1
        ? size : sizeof(written_data) - 1;
    memcpy(written_data, buffer, count);
    written_data[count] = '\0';
    return count;
}

int vfs_seek(vfs_file *file, long long offset, u32 origin) {
    assert(file == (vfs_file *)0x1000);
    assert(offset == 5 && origin == 0);
    return 0;
}

int vfs_close(vfs_file *file) {
    assert(file == (vfs_file *)0x1000);
    ++file_closes;
    return 0;
}

bool vfs_stat(const char *path, vfs_node_info *info) {
    assert(strcmp(path, "/vol/A/sample.txt") == 0);
    info->size = 123;
    info->type = VFS_NODE_FILE;
    return true;
}

vfs_directory *vfs_opendir(const char *path) {
    assert(strcmp(path, "/vol/A") == 0);
    return (vfs_directory *)0x2000;
}

int vfs_readdir(vfs_directory *directory, vfs_dir_entry *entry) {
    assert(directory == (vfs_directory *)0x2000);
    memset(entry, 0, sizeof(*entry));
    strcpy(entry->name, "sample.txt");
    entry->size = 123;
    entry->type = VFS_NODE_FILE;
    return 1;
}

int vfs_closedir(vfs_directory *directory) {
    assert(directory == (vfs_directory *)0x2000);
    ++directory_closes;
    return 0;
}

int vfs_remove(const char *path) {
    (void)path;
    return 0;
}

int vfs_mkdir(const char *path) {
    (void)path;
    return 0;
}

int vfs_rmdir(const char *path) {
    (void)path;
    return 0;
}

int vfs_rename(const char *path, const char *new_name) {
    (void)path;
    (void)new_name;
    return 0;
}

int main(void) {
    assert(syscall_dispatch(ANGOS_SYSCALL_CONSOLE_READ,(u64)user_memory,1,0)==(u64)-1);
    syscall_console_set_input_owner(42);
    assert(syscall_dispatch(ANGOS_SYSCALL_CONSOLE_READ,0x2000,1,0)==(u64)-1);
    keys="abc";
    assert(syscall_dispatch(ANGOS_SYSCALL_CONSOLE_READ,(u64)user_memory,2,0)==2);
    assert(memcmp(user_memory,"ab",2)==0);
    assert(syscall_dispatch(ANGOS_SYSCALL_CONSOLE_READ,(u64)user_memory,2,0)==1);
    assert(syscall_dispatch(ANGOS_SYSCALL_CONSOLE_READ,(u64)user_memory,2,0)==0);
    syscall_console_set_input_owner(0);
    strcpy((char *)user_memory, "/vol/A/sample.txt");
    strcpy((char *)user_memory + 256, "/vol/A");
    memcpy(user_memory + 512, "xyz", 3);

    u64 file = syscall_dispatch(
        ANGOS_SYSCALL_OPEN,
        (u64)user_memory,
        VFS_OPEN_READ | VFS_OPEN_WRITE,
        0
    );
    assert(file == 3);

    assert(syscall_dispatch(ANGOS_SYSCALL_READ, file,
                            (u64)(user_memory + 768), 3) == 3);
    assert(memcmp(user_memory + 768, "abc", 3) == 0);

    assert(syscall_dispatch(ANGOS_SYSCALL_FILE_WRITE, file,
                            (u64)(user_memory + 512), 3) == 3);
    assert(strcmp(written_data, "xyz") == 0);

    assert(syscall_dispatch(ANGOS_SYSCALL_SEEK, file, 5, 0) == 0);
    assert(syscall_dispatch(ANGOS_SYSCALL_READ, file, 0x2000, 3) == (u64)-1);

    assert(syscall_dispatch(ANGOS_SYSCALL_STAT, (u64)user_memory,
                            (u64)(user_memory + 1024), 0) == 0);
    vfs_node_info *info = (vfs_node_info *)(user_memory + 1024);
    assert(info->size == 123 && info->type == VFS_NODE_FILE);

    assert(syscall_dispatch(ANGOS_SYSCALL_CLOSE, file, 0, 0) == 0);
    assert(file_closes == 1);

    u64 directory = syscall_dispatch(
        ANGOS_SYSCALL_OPENDIR,
        (u64)(user_memory + 256),
        0,
        0
    );
    assert(directory == 3);
    assert(syscall_dispatch(ANGOS_SYSCALL_READDIR, directory,
                            (u64)(user_memory + 1400), 0) == 1);
    vfs_dir_entry *entry = (vfs_dir_entry *)(user_memory + 1400);
    assert(strcmp(entry->name, "sample.txt") == 0);
    assert(syscall_dispatch(ANGOS_SYSCALL_CLOSE, directory, 0, 0) == 0);
    assert(directory_closes == 1);

    file = syscall_dispatch(
        ANGOS_SYSCALL_OPEN,
        (u64)user_memory,
        VFS_OPEN_READ | VFS_OPEN_WRITE,
        0
    );
    assert(file == 3);
    syscall_task_cleanup(current_task);
    assert(file_closes == 2);

    u32 files_before = file_closes;
    u32 dirs_before = directory_closes;
    u64 owned_file = syscall_dispatch(ANGOS_SYSCALL_OPEN, (u64)user_memory,
        VFS_OPEN_READ | VFS_OPEN_WRITE, 0);
    u64 owned_dir = syscall_dispatch(ANGOS_SYSCALL_OPENDIR,
        (u64)(user_memory + 256), 0, 0);
    current_task = 43;
    u64 other_file = syscall_dispatch(ANGOS_SYSCALL_OPEN, (u64)user_memory,
        VFS_OPEN_READ | VFS_OPEN_WRITE, 0);
    assert(syscall_dispatch(ANGOS_SYSCALL_CLOSE, owned_file, 0, 0) == (u64)-1);
    syscall_task_cleanup(42);
    assert(file_closes == files_before + 1);
    assert(directory_closes == dirs_before + 1);
    syscall_task_cleanup(42);
    assert(file_closes == files_before + 1);
    assert(directory_closes == dirs_before + 1);
    assert(syscall_dispatch(ANGOS_SYSCALL_CLOSE, other_file, 0, 0) == 0);
    current_task = 42;
    assert(syscall_dispatch(ANGOS_SYSCALL_CLOSE, owned_dir, 0, 0) == (u64)-1);

    assert(syscall_dispatch(ANGOS_SYSCALL_WRITE,
                            (u64)user_memory, 3, 0) == 3);
    assert(strcmp(terminal_data, "/vo") == 0);

    strcpy((char *)user_memory + 1800, "/vol/A/program.elf");
    strcpy((char *)user_memory + 1900, "program");
    strcpy((char *)user_memory + 2000, "argument");
    u64 *arguments = (u64 *)(user_memory + 2100);
    arguments[0] = (u64)(user_memory + 1900);
    arguments[1] = (u64)(user_memory + 2000);
    arguments[2] = 0;
    assert(syscall_dispatch(
        ANGOS_SYSCALL_EXEC,
        (u64)(user_memory + 1800),
        (u64)arguments,
        0
    ) == 77);
    assert(syscall_dispatch(ANGOS_SYSCALL_YIELD, 0, 0, 0) == 0);
    assert(syscall_dispatch(ANGOS_SYSCALL_EXIT, 23, 0, 0) == (u64)-1);
    assert(requested_exit_code == 23);

    assert(syscall_dispatch(
        ANGOS_SYSCALL_PROCESS_INFO,
        77,
        (u64)(user_memory + 2400),
        0
    ) == 0);
    process_info *process = (process_info *)(user_memory + 2400);
    assert(process->id == 77 && process->parent_id == 42);
    assert(process->state == PROCESS_RUNNING && process->stack_size == 16384);
    current_task = 43;
    assert(syscall_dispatch(
        ANGOS_SYSCALL_PROCESS_INFO,
        77,
        (u64)(user_memory + 2600),
        0
    ) == (u64)-1);
    assert(syscall_dispatch(ANGOS_SYSCALL_PROCESS_TERMINATE, 77, 0, 0) == (u64)-1);
    current_task = 42;
    assert(syscall_dispatch(ANGOS_SYSCALL_PROCESS_TERMINATE, 77, 0, 0) == 0);
    assert(syscall_dispatch(ANGOS_SYSCALL_PROCESS_TERMINATE, 78, 0, 0) == (u64)-1);
    assert(syscall_dispatch(
        ANGOS_SYSCALL_PROCESS_WAIT,
        77,
        (u64)(user_memory + 2500),
        0
    ) == 0);
    assert(*(int *)(user_memory + 2500) == 9);
    assert(syscall_dispatch(
        ANGOS_SYSCALL_PROCESS_WAIT,
        77,
        0x2000,
        0
    ) == (u64)-1);
    assert(syscall_dispatch(
        ANGOS_SYSCALL_EXEC,
        (u64)(user_memory + 1800),
        0x2000,
        0
    ) == (u64)-1);
    return 0;
}
