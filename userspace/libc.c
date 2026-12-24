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
