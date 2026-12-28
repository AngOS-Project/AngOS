#ifndef ANGOS_USER_H
#define ANGOS_USER_H
#include <stddef.h>
#include <stdint.h>
_Noreturn void ang_exit(int status);
long ang_write(const void *data, size_t length);
uint64_t ang_task_id(void);
#define ANG_PROCESS_RUNNING 1U
#define ANG_PROCESS_EXITED 2U
#define ANG_PROCESS_TERMINATED 3U
long ang_exec(const char *path, const char *const *arguments);
typedef struct ang_process_info { uint64_t id; uint64_t parent_id; uint64_t switches; uint64_t stack_size; uint32_t state; int exit_code; } ang_process_info;
int ang_get_process_info(uint64_t id, ang_process_info *info);
int ang_process_info_get(uint64_t id, ang_process_info *info);
int ang_process_terminate(uint64_t id);
int ang_process_wait(uint64_t id, int *exit_code);
size_t ang_strlen(const char *s);
int ang_puts(const char *s);
long ang_read(void *data, size_t length);
int ang_readline(char *buffer, size_t capacity);
#define ANG_READ 1U
#define ANG_WRITE 2U
#define ANG_CREATE 4U
#define ANG_TRUNCATE 8U
#define ANG_APPEND 16U
#define ANG_FILE 1U
#define ANG_DIRECTORY 2U
typedef struct { uint64_t size; uint32_t type; } ang_file_info;
typedef struct { char name[256]; uint64_t size; uint32_t type; } ang_dir_entry;
int ang_open(const char *path, unsigned flags);
int ang_close(int fd);
long ang_file_read(int fd, void *data, size_t length);
long ang_file_write(int fd, const void *data, size_t length);
int ang_stat(const char *path, ang_file_info *info);
int ang_opendir(const char *path);
int ang_readdir(int fd, ang_dir_entry *entry);
int ang_remove(const char *path);
int ang_mkdir(const char *path);
int ang_rmdir(const char *path);
int ang_rename(const char *path, const char *name);
int ang_yield(void);
#endif
