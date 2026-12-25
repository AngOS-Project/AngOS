#include <arch/timer.h>
#include <types.h>
#include <stdio.h>
#include <stdlib.h>

static u64 current_ticks;
static u64 simulated_flags;
static u64 restored_flags;
static u32 flag_reads;
static u32 flag_restores;
static u32 waits;

u64 arch_timer_ticks(void)
{
    return current_ticks;
}

void arch_timer_wait(void)
{
    ++waits;
    ++current_ticks;
    simulated_flags |= 1ULL << 9;
}

u64 arch_flags_read(void)
{
    ++flag_reads;
    return simulated_flags;
}

void arch_flags_restore(u64 flags)
{
    restored_flags = flags;
    simulated_flags = flags;
    ++flag_restores;
}

static void expect(bool condition, const char *message)
{
    if (condition)
        return;

    fprintf(stderr, "FAIL: %s\n", message);
    exit(1);
}

int main(void)
{
    simulated_flags = 0x202;
    timer_sleep_ticks(3);
    expect(current_ticks == 3, "sleep waits for requested ticks");
    expect(waits == 3, "sleep waits once per elapsed tick");
    expect(restored_flags == 0x202, "enabled interrupt state is restored");

    current_ticks = UINT64_MAX - 1;
    simulated_flags = 0x2;
    timer_sleep_ticks(3);
    expect(current_ticks == 1, "tick counter wraps safely");
    expect(restored_flags == 0x2, "disabled interrupt state is restored");

    u32 previous_reads = flag_reads;
    u32 previous_restores = flag_restores;
    timer_sleep_ticks(0);
    expect(flag_reads == previous_reads, "zero-length sleep does not read flags");
    expect(flag_restores == previous_restores, "zero-length sleep does not restore flags");

    puts("Timer sleep tests passed.");
    return 0;
}
