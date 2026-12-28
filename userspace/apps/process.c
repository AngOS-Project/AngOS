#include <angos.h>

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    uint64_t parent = ang_task_id();
    if (!parent) {
        ang_puts("PROCESS TEST: FAIL (invalid task ID)");
        return 1;
    }
    ang_puts("PROCESS TEST: task ID PASS");

    if (ang_yield() != 0) {
        ang_puts("PROCESS TEST: FAIL (yield)");
        return 2;
    }
    ang_puts("PROCESS TEST: yield PASS");

    long child = ang_exec("/vol/A/APPS/HELLO.ELF", 0);
    if (child <= 0 || (uint64_t)child == parent) {
        ang_puts("PROCESS TEST: FAIL (child creation)");
        return 3;
    }

    ang_process_info info;
    if (ang_get_process_info((uint64_t)child, &info) != 0 ||
        info.id != (uint64_t)child || info.parent_id != parent ||
        (info.state != 1 && info.state != 2)) {
        ang_puts("PROCESS TEST: FAIL (process information)");
        return 4;
    }
    ang_puts("PROCESS TEST: child creation and information PASS");

    int status = -1;
    if (ang_process_wait((uint64_t)child, &status) != 0 || status != 0) {
        ang_puts("PROCESS TEST: FAIL (child wait or exit status)");
        return 5;
    }
    ang_puts("PROCESS TEST: child wait and exit status PASS");

    if (ang_process_wait((uint64_t)child, &status) == 0) {
        ang_puts("PROCESS TEST: FAIL (duplicate wait)");
        return 6;
    }
    ang_puts("PROCESS TEST: duplicate wait rejected PASS");

    for (unsigned i = 0; i < 8; ++i) {
        child = ang_exec("/vol/A/APPS/HELLO.ELF", 0);
        if (child <= 0 || ang_process_wait((uint64_t)child, &status) != 0 ||
            status != 0) {
            ang_puts("PROCESS TEST: FAIL (repeated child launch)");
            return 7;
        }
    }
    ang_puts("PROCESS TEST: repeated child launches PASS");

    child = ang_exec("/vol/A/APPS/EXITCODE.ELF", 0);
    if (child <= 0 || ang_process_wait((uint64_t)child, &status) != 0 ||
        status != 7) {
        ang_puts("PROCESS TEST: FAIL (nonzero child exit status)");
        return 8;
    }
    ang_puts("PROCESS TEST: nonzero child exit status PASS");
    ang_puts("PROCESS TEST: ALL CHECKS PASSED");
    return 0;
}
