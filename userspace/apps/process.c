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

    const char *paths[3] = {
        "/vol/A/APPS/HELLO.ELF",
        "/vol/A/APPS/EXITCODE.ELF",
        "/vol/A/APPS/HELLO.ELF"
    };
    const int expected[3] = {0, 7, 0};
    uint64_t children[3];

    for (unsigned i = 0; i < 3; ++i) {
        long id = ang_exec(paths[i], 0);
        if (id <= 0 || (uint64_t)id == parent) {
            ang_puts("PROCESS TEST: FAIL (concurrent child creation)");
            return 9;
        }
        children[i] = (uint64_t)id;
        for (unsigned j = 0; j < i; ++j) {
            if (children[j] == children[i]) {
                ang_puts("PROCESS TEST: FAIL (duplicate concurrent child ID)");
                return 10;
            }
        }
    }

    for (unsigned i = 0; i < 3; ++i) {
        if (ang_get_process_info(children[i], &info) != 0 ||
            info.id != children[i] || info.parent_id != parent) {
            ang_puts("PROCESS TEST: FAIL (concurrent child information)");
            return 11;
        }
    }
    ang_puts("PROCESS TEST: concurrent child creation PASS");

    for (unsigned i = 3; i > 0; --i) {
        unsigned index = i - 1;
        status = -1;
        if (ang_process_wait(children[index], &status) != 0 ||
            status != expected[index]) {
            ang_puts("PROCESS TEST: FAIL (reverse-order child wait)");
            return 12;
        }
    }
    ang_puts("PROCESS TEST: reverse-order child waits PASS");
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

    ang_puts("PROCESS TEST: termination and cleanup PASS");

    for (unsigned i = 0; i < 128; ++i) {
        const char *path = i & 1 ? "/vol/A/APPS/WAITCHILD.ELF" : "/vol/A/APPS/EXITCODE.ELF";
        child = ang_exec(path, 0);
        if (child <= 0) {
            ang_puts("PROCESS TEST: FAIL (stress child creation)");
            return 13;
        }
        if (i & 1) {
            if (ang_yield() != 0 ||
                ang_process_terminate((uint64_t)child) != 0) {
                ang_puts("PROCESS TEST: FAIL (stress child termination)");
                return 14;
            }
        }
        status = 0;
        if (ang_process_wait((uint64_t)child, &status) != 0 ||
            status != (i & 1 ? -1 : 7)) {
            ang_puts("PROCESS TEST: FAIL (stress child wait or exit status)");
            return 15;
        }
        if (ang_process_wait((uint64_t)child, &status) == 0) {
            ang_puts("PROCESS TEST: FAIL (stress duplicate wait accepted)");
            return 16;
        }
    }
    ang_puts("PROCESS TEST: 128 mixed launches and terminations PASS");

    if (ang_exec("/vol/A/APPS/NOTFOUND.ELF", 0) >= 0) {
        ang_puts("PROCESS TEST: FAIL (missing executable accepted)");
        return 17;
    }
    if (ang_process_wait(0, &status) == 0 ||
        ang_process_terminate(0) == 0 ||
        ang_process_info_get(0, &info) == 0) {
        ang_puts("PROCESS TEST: FAIL (invalid process ID accepted)");
        return 18;
    }
    ang_puts("PROCESS TEST: invalid requests rejected PASS");

    ang_puts("PROCESS TEST: ALL CHECKS PASSED");
    return 0;
}
