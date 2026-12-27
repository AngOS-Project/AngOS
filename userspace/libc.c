#include <angos.h>
static long call3(long n, uintptr_t a, uintptr_t b, uintptr_t c) {
    long result;
    __asm__ volatile("syscall" : "=a"(result) : "a"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
    return result;
}
_Noreturn void ang_exit(int status) {
    call3(1, (uintptr_t)status, 0, 0);
    for (;;) __asm__ volatile("ud2");
}
long ang_write(const void *data, size_t length) {
    const char *p = data;
    size_t total = 0;
    while (total < length) {
        size_t n = length - total;
        if (n > 128) n = 128;
        long r = call3(2, (uintptr_t)(p + total), n, 0);
        if (r < 0) return total ? (long)total : -1;
        if (!r) break;
        total += (size_t)r;
    }
    return (long)total;
}
uint64_t ang_task_id(void) { return (uint64_t)call3(0, 0, 0, 0); }
size_t ang_strlen(const char *s) { size_t n = 0; while (s[n]) ++n; return n; }
int ang_puts(const char *s) {
    size_t n = ang_strlen(s);
    return ang_write(s, n) == (long)n && ang_write("\n", 1) == 1 ? 0 : -1;
}

long ang_read(void *data, size_t length) {
    if (!length) return 0;
    if (!data) return -1;
    long r;
    do {
        size_t n = length > 128 ? 128 : length;
        r = call3(20, (uintptr_t)data, n, 0);
        if (!r) call3(16, 0, 0, 0);
    } while (!r);
    return r;
}
int ang_readline(char *buffer, size_t capacity) {
    if (!buffer || !capacity) return -1;
    size_t n = 0;
    for (;;) {
        char c;
        if (ang_read(&c, 1) != 1) return -1;
        if (c == '\n') { ang_write("\n", 1); break; }
        if (c == '\b') {
            if (n) { --n; ang_write("\b", 1); }
        } else if (c >= ' ' && c <= '~' && n + 1 < capacity) {
            buffer[n++] = c; ang_write(&c, 1);
        }
    }
    buffer[n] = 0;
    return (int)n;
}
int ang_open(const char *p, unsigned f) { return (int)call3(3,(uintptr_t)p,f,0); }
int ang_close(int fd) { return (int)call3(4,(uintptr_t)fd,0,0); }
long ang_file_read(int fd, void *p, size_t n) { return call3(5,(uintptr_t)fd,(uintptr_t)p,n); }
long ang_file_write(int fd, const void *p, size_t n) { return call3(6,(uintptr_t)fd,(uintptr_t)p,n); }
int ang_stat(const char *p, ang_file_info *i) { return (int)call3(8,(uintptr_t)p,(uintptr_t)i,0); }
int ang_opendir(const char *p) { return (int)call3(9,(uintptr_t)p,0,0); }
int ang_readdir(int fd, ang_dir_entry *e) { return (int)call3(10,(uintptr_t)fd,(uintptr_t)e,0); }
int ang_remove(const char *p) { return (int)call3(11,(uintptr_t)p,0,0); }
int ang_mkdir(const char *p) { return (int)call3(12,(uintptr_t)p,0,0); }
int ang_rmdir(const char *p) { return (int)call3(13,(uintptr_t)p,0,0); }
int ang_rename(const char *p,const char *n) { return (int)call3(14,(uintptr_t)p,(uintptr_t)n,0); }
int ang_yield(void) { return (int)call3(16,0,0,0); }

long ang_exec(const char *path, const char *const arguments[]) {
    if (!path) return -1;
    return call3(15, (uintptr_t)path, (uintptr_t)arguments, 0);
}
int ang_process_info_get(uint64_t id, ang_process_info *info) {
    if (!id || !info) return -1;
    return (int)call3(17, (uintptr_t)id, (uintptr_t)info, 0);
}
int ang_process_terminate(uint64_t id) {
    if (!id) return -1;
    return (int)call3(18, (uintptr_t)id, 0, 0);
}
int ang_process_wait(uint64_t id, int *exit_code) {
    if (!id || !exit_code) return -1;
    return (int)call3(19, (uintptr_t)id, (uintptr_t)exit_code, 0);
}
