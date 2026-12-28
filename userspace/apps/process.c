#include <angos.h>

int main(int argc, char **argv) {
    if (argc != 2) {
        ang_puts("Usage: process <executable-path>");
        return 1;
    }

    const char *child_arguments[] = { argv[1], 0 };
    long child = ang_exec(argv[1], child_arguments);
    if (child < 0) {
        ang_puts("process: exec failed");
        return 1;
    }

    int status = 0;
    if (ang_process_wait((uint64_t)child, &status) != 0 || status != 7) {
        ang_puts("process: child exit status check failed");
        return 1;
    }

    if (ang_process_wait((uint64_t)child, &status) == 0 ||
        ang_process_terminate((uint64_t)child) == 0) {
        ang_puts("process: completed child accepted a duplicate operation");
        return 1;
    }

    ang_process_info info;
    if (ang_process_info_get((uint64_t)child, &info) != 0 ||
        info.id != (uint64_t)child ||
        info.parent_id != ang_task_id() ||
        info.state != ANG_PROCESS_EXITED ||
        info.exit_code != 7) {
        ang_puts("process: child information check failed");
        return 1;
    }

    if (ang_exec("/vol/A/APPS/MISSING.ELF", child_arguments) >= 0) {
        ang_puts("process: invalid executable was accepted");
        return 1;
    }

    long terminated = ang_exec("/vol/A/APPS/WAITCHILD.ELF", 0);
    if (terminated < 0 || ang_yield() != 0 ||
        ang_process_info_get((uint64_t)terminated, &info) != 0 ||
        info.state != ANG_PROCESS_RUNNING || info.switches == 0) {
        ang_puts("process: long-running child did not start");
        return 1;
    }

    if (ang_process_terminate((uint64_t)terminated) != 0 ||
        ang_process_terminate((uint64_t)terminated) == 0) {
        ang_puts("process: child termination check failed");
        return 1;
    }

    status = 0;
    if (ang_process_wait((uint64_t)terminated, &status) != 0 || status != -1) {
        ang_puts("process: termination status check failed");
        return 1;
    }

    if (ang_process_info_get((uint64_t)terminated, &info) != 0 ||
        info.state != ANG_PROCESS_TERMINATED || info.exit_code != -1) {
        ang_puts("process: terminated process information check failed");
        return 1;
    }

    if (ang_process_wait((uint64_t)terminated, &status) == 0 ||
        ang_process_terminate((uint64_t)terminated) == 0) {
        ang_puts("process: reaped child accepted a duplicate operation");
        return 1;
    }

    ang_puts("Userspace process API: PASS");
    return 0;
}
