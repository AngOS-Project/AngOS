#ifndef KERNEL_SYSCALL_H
#define KERNEL_SYSCALL_H

#include <types.h>

#define ANGOS_SYSCALL_GET_TASK_ID 0
#define ANGOS_SYSCALL_EXIT 1
#define ANGOS_SYSCALL_WRITE 2

#ifdef __cplusplus
extern "C" {
#endif

bool init_syscall(void);
bool syscall_console_write_seen(void);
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
