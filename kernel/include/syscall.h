#ifndef KERNEL_SYSCALL_H
#define KERNEL_SYSCALL_H

#include <types.h>

#define ANGOS_SYSCALL_GET_TASK_ID 0
#define ANGOS_SYSCALL_EXIT 1
#define ANGOS_SYSCALL_WRITE 2
#define ANGOS_SYSCALL_OPEN 3
#define ANGOS_SYSCALL_CLOSE 4
#define ANGOS_SYSCALL_READ 5
#define ANGOS_SYSCALL_FILE_WRITE 6
#define ANGOS_SYSCALL_SEEK 7
#define ANGOS_SYSCALL_STAT 8
#define ANGOS_SYSCALL_OPENDIR 9
#define ANGOS_SYSCALL_READDIR 10
#define ANGOS_SYSCALL_REMOVE 11
#define ANGOS_SYSCALL_MKDIR 12
#define ANGOS_SYSCALL_RMDIR 13
#define ANGOS_SYSCALL_RENAME 14
#define ANGOS_SYSCALL_EXEC 15
#define ANGOS_SYSCALL_YIELD 16
#define ANGOS_SYSCALL_PROCESS_INFO 17
#define ANGOS_SYSCALL_PROCESS_TERMINATE 18
#define ANGOS_SYSCALL_PROCESS_WAIT 19
#define ANGOS_SYSCALL_CONSOLE_READ 20

#ifdef __cplusplus
extern "C" {
#endif

bool init_syscall(void);
bool syscall_console_write_seen(void);
void syscall_console_set_input_owner(u64 owner);
void syscall_task_cleanup(u64 owner);
void syscall_task_context_switch(u32 previous, u32 next);
u64 syscall_dispatch(u64 number, u64 arg1, u64 arg2, u64 arg3);
void sys_handler(void);
void enter_userspace(void *RIP, void *RSP);

void debug_log(char *format, ...);
void error(const char *format, ...);
void memdump(const void *ptr, size_t count);

unsigned int logs(char *str);
void logchar(char c);

#ifdef __cplusplus
}
#endif

#endif
