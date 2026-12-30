#include <assert.h>
#include <globals.h>
#include <memory/paging.h>
#include <process.h>
#include <syscall.h>
#include <task.h>
#include <arch/context.h>

static struct table kernel_root;
static struct table child_root;
static u32 cleanup_calls;
static u32 termination_calls;
static u32 address_space_destroys;
static u64 last_cleaned_task;
static u64 last_terminated_task;
static struct table *destroyed_root;
static bool allow_address_space_destroy = true;

u64 arch_flags_read(void) {
    return 0x202;
}

void arch_flags_restore(u64 flags) {
    (void)flags;
}

void arch_halt(void) {
}

static void empty_task(void *argument) {
    (void)argument;
}

struct table *paging_kernel_address_space(void) {
    return &kernel_root;
}

bool paging_activate_address_space(struct table *root) {
    return root != 0;
}

bool paging_destroy_address_space(struct table *root) {
    ++address_space_destroys;
    destroyed_root = root;
    return allow_address_space_destroy;
}

void *find_physaddr(void *address) {
    return address;
}

void syscall_task_cleanup(u64 id) {
    ++cleanup_calls;
    last_cleaned_task = id;
}

void process_task_terminated(u64 id) {
    ++termination_calls;
    last_terminated_task = id;
}

void process_task_finished(u64 id, int exit_code) {
    (void)id;
    (void)exit_code;
}

void syscall_task_context_switch(u32 previous, u32 next) {
    (void)previous;
    (void)next;
}

arch_stack_pointer arch_context_init(void *stack, size_t stack_size, void (*entry)(void)) {
    (void)stack_size;
    (void)entry;
    return (arch_stack_pointer)stack;
}

void arch_context_switch(arch_stack_pointer *old_stack, arch_stack_pointer new_stack) {
    (void)old_stack;
    (void)new_stack;
}

int main(void) {
    assert(task_init());
    assert(task_count() == 1);
    assert(task_current_id() == 0);
    assert(task_create(0, 0, 0) == 0);
    assert(task_create(empty_task, 0, TASK_MIN_STACK_SIZE - 1) == 0);
    assert(task_create(empty_task, 0, TASK_MAX_STACK_SIZE + 1) == 0);

    u64 id = task_create(empty_task, 0, 0);
    assert(id != 0);
    assert(task_count() == 2);

    task_info info;
    assert(task_get_info(id, &info));
    assert(info.id == id);
    assert(info.state == TASK_READY);
    assert(info.stack_size == TASK_DEFAULT_STACK_SIZE);

    assert(task_block(id));
    assert(task_get_info(id, &info));
    assert(info.state == TASK_BLOCKED);
    assert(task_unblock(id));
    assert(task_get_info(id, &info));
    assert(info.state == TASK_READY);
    assert(!task_unblock(id));

    assert(task_set_address_space(id, &child_root));
    assert(!task_set_address_space(id, &child_root));
    assert(!task_set_address_space(999, &child_root));

    assert(task_cancel(id));
    assert(cleanup_calls == 1);
    assert(last_cleaned_task == id);
    assert(termination_calls == 1);
    assert(last_terminated_task == id);
    assert(address_space_destroys == 1);
    assert(destroyed_root == &child_root);
    assert(!task_get_info(id, &info));
    assert(task_count() == 1);
    assert(!task_cancel(id));
    assert(!task_cancel(0));

    u64 second = task_create(empty_task, 0, TASK_MIN_STACK_SIZE);
    assert(second > id);
    assert(task_get_info(second, &info));
    assert(info.stack_size == TASK_MIN_STACK_SIZE);
    assert(task_cancel(second));
    assert(cleanup_calls == 2);
    assert(termination_calls == 2);
    assert(address_space_destroys == 1);
    assert(task_count() == 1);


    u64 failed_cleanup = task_create(empty_task, 0, TASK_MIN_STACK_SIZE);
    assert(failed_cleanup != 0);
    assert(task_set_address_space(failed_cleanup, &child_root));
    allow_address_space_destroy = false;
    u32 failed_destroy_before = address_space_destroys;
    assert(!task_cancel(failed_cleanup));
    assert(task_get_info(failed_cleanup, &info));
    assert(info.state == TASK_FINISHED);
    assert(address_space_destroys == failed_destroy_before + 1);
    allow_address_space_destroy = true;
    u64 recovered = task_create(empty_task, 0, TASK_MIN_STACK_SIZE);
    assert(recovered != 0);
    assert(!task_get_info(failed_cleanup, &info));
    assert(task_cancel(recovered));
    
    u32 cleanup_before = cleanup_calls;
    u32 termination_before = termination_calls;
    u32 destroys_before = address_space_destroys;
    for (u32 i = 0; i < TASK_MAX_COUNT * 3; ++i) {
        u64 repeated = task_create(empty_task, 0, TASK_MIN_STACK_SIZE);
        assert(repeated != 0);
        assert(task_set_address_space(repeated, &child_root));
        assert(task_cancel(repeated));
        assert(!task_get_info(repeated, &info));
        assert(task_count() == 1);
    }
    assert(cleanup_calls == cleanup_before + TASK_MAX_COUNT * 3);
    assert(termination_calls == termination_before + TASK_MAX_COUNT * 3);
    assert(address_space_destroys == destroys_before + TASK_MAX_COUNT * 3);

    return 0;
}
