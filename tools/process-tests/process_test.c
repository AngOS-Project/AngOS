#include <assert.h>
#include <process.h>
#include <task.h>
#include <arch/interrupts.h>

bool process_test_reserve_context(u64 id);
u64 process_test_register(
    u64 id,
    u64 parent_id,
    process_state state,
    int exit_code
);

static u64 current_task = 10;
static u64 unblocked_task;
static u64 child_to_finish;
static u64 cancelled_task;
static int child_exit_code;
static u32 block_calls;
static bool block_fails;

void arch_halt(void) {
    assert(0);
}

u64 task_current_id(void) {
    return current_task;
}

bool task_get_info(u64 id, task_info *info) {
    (void)id;
    (void)info;
    return false;
}

bool task_unblock(u64 id) {
    unblocked_task = id;
    return true;
}

bool task_block(u64 id) {
    assert(id == current_task);
    ++block_calls;
    if (block_fails)
        return false;
    process_task_finished(child_to_finish, child_exit_code);
    return true;
}

bool task_cancel(u64 id) {
    cancelled_task = id;
    process_task_terminated(id);
    return true;
}

void task_exit_with_code(int exit_code) {
    (void)exit_code;
    assert(0);
}

static void test_exit_code_and_single_wait(void) {
    int exit_code = -99;

    assert(process_test_register(20, 10, PROCESS_RUNNING, 0) == 20);
    process_task_finished(20, 42);
    assert(unblocked_task == 10);
    assert(process_wait(20, &exit_code));
    assert(exit_code == 42);
    assert(!process_wait(20, &exit_code));
}

static void test_parent_ownership(void) {
    int exit_code = 0;

    assert(process_test_register(30, 10, PROCESS_EXITED, 7) == 30);
    current_task = 11;
    assert(!process_wait(30, &exit_code));
    current_task = 10;
    assert(process_wait(30, &exit_code));
    assert(exit_code == 7);
}

static void test_wait_blocks_until_child_finishes(void) {
    int exit_code = 0;

    assert(process_test_register(40, 10, PROCESS_RUNNING, 0) == 40);
    child_to_finish = 40;
    child_exit_code = 23;
    assert(process_wait(40, &exit_code));
    assert(exit_code == 23);
    assert(block_calls == 1);
    assert(unblocked_task == 10);
}

static void test_wait_recovers_after_block_failure(void) {
    int exit_code = 0;
    process_info info;

    assert(process_test_register(41, 10, PROCESS_RUNNING, 0) == 41);
    block_fails = true;
    assert(!process_wait(41, &exit_code));
    assert(process_get_info(41, &info));
    assert(info.state == PROCESS_RUNNING);

    block_fails = false;
    process_task_finished(41, 24);
    assert(process_wait(41, &exit_code));
    assert(exit_code == 24);
}

static void test_terminated_child(void) {
    int exit_code = 0;
    process_info info;

    assert(process_test_register(50, 10, PROCESS_RUNNING, 0) == 50);
    process_task_terminated(50);
    assert(process_get_info(50, &info));
    assert(info.state == PROCESS_TERMINATED);
    assert(info.exit_code == -1);
    assert(process_wait(50, &exit_code));
    assert(exit_code == -1);
}

static void test_terminate_requires_parent(void) {
    int exit_code = 0;
    process_info info;

    assert(process_test_register(51, 10, PROCESS_RUNNING, 0) == 51);
    current_task = 11;
    assert(!process_terminate(51));
    assert(cancelled_task == 0);

    current_task = 10;
    assert(process_terminate(51));
    assert(cancelled_task == 51);
    assert(process_get_info(51, &info));
    assert(info.state == PROCESS_TERMINATED);
    assert(info.exit_code == -1);
    assert(process_wait(51, &exit_code));
    assert(exit_code == -1);
}

static void test_kernel_parent_can_wait(void) {
    int exit_code = 0;

    current_task = 0;
    assert(process_test_register(70, 0, PROCESS_RUNNING, 0) == 70);
    process_task_finished(70, 6);
    assert(process_wait(70, &exit_code));
    assert(exit_code == 6);
    assert(!process_wait(70, &exit_code));
    current_task = 10;
}

static void test_orphan_reparenting(void) {
    process_info info;

    assert(process_test_register(60, 10, PROCESS_RUNNING, 0) == 60);
    assert(process_test_register(61, 60, PROCESS_RUNNING, 0) == 61);
    process_task_finished(60, 0);
    assert(process_get_info(61, &info));
    assert(info.parent_id == 0);
    process_task_finished(61, 5);
    assert(process_get_info(61, &info));
    assert(info.state == PROCESS_EXITED);
    assert(info.exit_code == 5);
}

static void test_completed_record_reuse(void) {
    for (u64 id = 100; id < 200; ++id) {
        int exit_code = -1;
        assert(process_test_register(id, 10, PROCESS_RUNNING, 0) == id);
        process_task_finished(id, (int)(id - 100));
        assert(process_wait(id, &exit_code));
        assert(exit_code == (int)(id - 100));
    }
}

static void test_invalid_waits_and_duplicate_finish(void) {
    int exit_code = 0;
    process_info info;

    assert(process_test_register(300, 10, PROCESS_RUNNING, 0) == 300);
    assert(!process_wait(300, 0));
    assert(!process_wait(10, &exit_code));
    assert(!process_get_info(0, &info));
    assert(!process_get_info(999, &info));

    process_task_finished(300, 8);
    process_task_finished(300, 99);
    assert(process_get_info(300, &info));
    assert(info.state == PROCESS_EXITED);
    assert(info.exit_code == 8);
    assert(process_wait(300, &exit_code));
    assert(exit_code == 8);
}

static void test_unstarted_context_reclamation(void) {
    for (u64 id = 1000; id < 1100; ++id) {
        assert(process_test_reserve_context(id));
        process_task_terminated(id);
    }

    for (u64 id = 2000; id < 2032; ++id)
        assert(process_test_reserve_context(id));
    assert(!process_test_reserve_context(3000));

    process_task_terminated(2007);
    assert(process_test_reserve_context(3000));
    for (u64 id = 2000; id < 2032; ++id)
        process_task_terminated(id);
    process_task_terminated(3000);
}


static void test_repeated_completion_and_termination(void) {
    for (u64 id = 400; id < 500; ++id) {
        int status = 0;
        process_info info;
        assert(process_test_register(id, 10, PROCESS_RUNNING, 0) == id);
        if (id & 1) {
            assert(process_terminate(id));
            assert(!process_terminate(id));
            process_task_finished(id, 17);
            assert(process_get_info(id, &info));
            assert(info.state == PROCESS_TERMINATED);
            assert(process_wait(id, &status));
            assert(status == -1);
        } else {
            process_task_finished(id, 17);
            process_task_terminated(id);
            assert(!process_terminate(id));
            assert(process_get_info(id, &info));
            assert(info.state == PROCESS_EXITED);
            assert(process_wait(id, &status));
            assert(status == 17);
        }
        assert(!process_wait(id, &status));
    }
}

int main(void) {
    test_exit_code_and_single_wait();
    test_parent_ownership();
    test_wait_blocks_until_child_finishes();
    test_wait_recovers_after_block_failure();
    test_terminated_child();
    test_terminate_requires_parent();
    test_kernel_parent_can_wait();
    test_orphan_reparenting();
    test_completed_record_reuse();
    test_invalid_waits_and_duplicate_finish();
    test_unstarted_context_reclamation();
    test_repeated_completion_and_termination();
    return 0;
}
