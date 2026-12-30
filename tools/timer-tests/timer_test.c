#include <arch/timer.h>
#include <types.h>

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

static bool expect(bool condition)
{
    return condition;
}

int main(void)
{
    simulated_flags = 0x202;
    timer_sleep_ticks(3);
    if (!expect(current_ticks == 3))
        return 1;
    if (!expect(waits == 3))
        return 2;
    if (!expect(restored_flags == 0x202))
        return 3;

    current_ticks = UINT64_MAX - 1;
    simulated_flags = 0x2;
    timer_sleep_ticks(3);
    if (!expect(current_ticks == 1))
        return 4;
    if (!expect(restored_flags == 0x2))
        return 5;

    u32 previous_reads = flag_reads;
    u32 previous_restores = flag_restores;
    timer_sleep_ticks(0);
    if (!expect(flag_reads == previous_reads))
        return 6;
    if (!expect(flag_restores == previous_restores))
        return 7;

    return 0;
}
