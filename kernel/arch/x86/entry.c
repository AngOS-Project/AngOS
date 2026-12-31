#if !defined(__i386__)
#error This file requires 32-bit x86
#endif

#include <arch/x86/init.h>
#include <arch/x86/io.h>
#include <arch/timer.h>
#include <elf32.h>
#include <memory.h>
#include <string.h>
#include <arch/x86/user_process.h>

static void serial_init(void)
{
    outb(0x3F9, 0);
    outb(0x3FB, 0x80);
    outb(0x3F8, 3);
    outb(0x3F9, 0);
    outb(0x3FB, 3);
    outb(0x3FA, 0xC7);
    outb(0x3FC, 0x0B);
}

static void serial_write(const char *message)
{
    while (*message) {
        unsigned int timeout = 100000;
        while (timeout-- && !(inb(0x3FD) & 0x20))
            ;
        if (inb(0x3FD) & 0x20)
            outb(0x3F8, (unsigned char)*message);
        ++message;
    }
}

static void elf_test_put16(u8 *p, u16 value)
{
    p[0] = (u8)value;
    p[1] = (u8)(value >> 8);
}

static void elf_test_put32(u8 *p, u32 value)
{
    p[0] = (u8)value;
    p[1] = (u8)(value >> 8);
    p[2] = (u8)(value >> 16);
    p[3] = (u8)(value >> 24);
}

static bool x86_user_process_scheduler_test(void)
{
    static const u8 program_a[95] = {
        0xB8, 0x02, 0x00, 0x00, 0x00, /* write */
        0xBB, 0x50, 0x00, 0x01, 0x00, /* message at 0x10050 */
        0xB9, 0x0F, 0x00, 0x00, 0x00, /* 15 bytes */
        0xCD, 0x80,
        0x83, 0xF8, 0x0F,             /* require write result == 15 */
        0x75, 0x21,                   /* otherwise exit with 99 */
        0xB8, 0x00, 0x00, 0x00, 0x00, /* get task id */
        0xCD, 0x80,
        0x83, 0xF8, 0x01,             /* process A must be id 1 */
        0x75, 0x15,
        0xB8, 0x10, 0x00, 0x00, 0x00, /* yield */
        0xCD, 0x80,
        0xB8, 0x01, 0x00, 0x00, 0x00, /* exit */
        0xBB, 0x0B, 0x00, 0x00, 0x00, /* status 11 */
        0xCD, 0x80,
        0x0F, 0x0B,
        0xB8, 0x01, 0x00, 0x00, 0x00, /* failure exit */
        0xBB, 0x63, 0x00, 0x00, 0x00, /* status 99 */
        0xCD, 0x80,
        0x0F, 0x0B,
        [80] = 'U', [81] = 'S', [82] = 'E', [83] = 'R', [84] = ' ',
        [85] = 'P', [86] = 'R', [87] = 'O', [88] = 'C', [89] = 'E',
        [90] = 'S', [91] = 'S', [92] = ' ', [93] = 'A', [94] = '\n'
    };
    static const u8 program_b[] = {
        0xB8, 0x00, 0x00, 0x00, 0x00, /* get task id */
        0xCD, 0x80,
        0x83, 0xF8, 0x02,             /* process B must be id 2 */
        0x75, 0x15,                   /* otherwise exit with 99 */
        0xB8, 0x10, 0x00, 0x00, 0x00, /* yield */
        0xCD, 0x80,
        0xB8, 0x01, 0x00, 0x00, 0x00, /* exit */
        0xBB, 0x16, 0x00, 0x00, 0x00, /* status 22 */
        0xCD, 0x80,
        0x0F, 0x0B,
        0xB8, 0x01, 0x00, 0x00, 0x00, /* failure exit */
        0xBB, 0x63, 0x00, 0x00, 0x00, /* status 99 */
        0xCD, 0x80,
        0x0F, 0x0B
    };
    u8 elf_a[192], elf_b[160];
    size_t elf_a_length = 84U + sizeof(program_a);
    size_t elf_b_length = 84U + sizeof(program_b);

    memset(elf_a, 0, sizeof(elf_a));
    elf_a[0] = 0x7F;
    elf_a[1] = 'E';
    elf_a[2] = 'L';
    elf_a[3] = 'F';
    elf_a[4] = 1;
    elf_a[5] = 1;
    elf_a[6] = 1;
    elf_test_put16(elf_a + 16, 2);
    elf_test_put16(elf_a + 18, 3);
    elf_test_put32(elf_a + 20, 1);
    elf_test_put32(elf_a + 24, 0x10000);
    elf_test_put32(elf_a + 28, 52);
    elf_test_put16(elf_a + 40, 52);
    elf_test_put16(elf_a + 42, 32);
    elf_test_put16(elf_a + 44, 1);
    elf_test_put32(elf_a + 52, 1);
    elf_test_put32(elf_a + 56, 84);
    elf_test_put32(elf_a + 60, 0x10000);
    elf_test_put32(elf_a + 68, sizeof(program_a));
    elf_test_put32(elf_a + 72, sizeof(program_a) + 8U);
    elf_test_put32(elf_a + 76, ELF32_SEGMENT_READ | ELF32_SEGMENT_EXECUTE);
    elf_test_put32(elf_a + 80, 1);
    memcpy(elf_a + 84, program_a, sizeof(program_a));

    memset(elf_b, 0, sizeof(elf_b));
    elf_b[0] = 0x7F;
    elf_b[1] = 'E';
    elf_b[2] = 'L';
    elf_b[3] = 'F';
    elf_b[4] = 1;
    elf_b[5] = 1;
    elf_b[6] = 1;
    elf_test_put16(elf_b + 16, 2);
    elf_test_put16(elf_b + 18, 3);
    elf_test_put32(elf_b + 20, 1);
    elf_test_put32(elf_b + 24, 0x20000);
    elf_test_put32(elf_b + 28, 52);
    elf_test_put16(elf_b + 40, 52);
    elf_test_put16(elf_b + 42, 32);
    elf_test_put16(elf_b + 44, 1);
    elf_test_put32(elf_b + 52, 1);
    elf_test_put32(elf_b + 56, 84);
    elf_test_put32(elf_b + 60, 0x20000);
    elf_test_put32(elf_b + 68, sizeof(program_b));
    elf_test_put32(elf_b + 72, sizeof(program_b) + 8U);
    elf_test_put32(elf_b + 76, ELF32_SEGMENT_READ | ELF32_SEGMENT_EXECUTE);
    elf_test_put32(elf_b + 80, 1);
    memcpy(elf_b + 84, program_b, sizeof(program_b));

    u32 first = x86_user_process_create_elf(elf_a, elf_a_length);
    u32 second = x86_user_process_create_elf(elf_b, elf_b_length);
    if (!first || !second || first == second ||
        x86_user_process_count() != 2U)
        return false;

    if (!x86_user_process_run())
        return false;

    int first_exit = -1, second_exit = -1;
    return x86_user_process_count() == 0U &&
           x86_user_process_get_exit_code(first, &first_exit) &&
           x86_user_process_get_exit_code(second, &second_exit) &&
           first_exit == 11 && second_exit == 22;
}

void angos_x86_main(const tosaithe_loader_data *loader_data)
{
    serial_init();

    if (!x86_init_foundation(loader_data)) {
        serial_write("ANGOS X86 FOUNDATION FAIL\r\n");
        return;
    }

    serial_write("ANGOS X86 FOUNDATION PASS\r\n");
    if (!x86_user_process_scheduler_test()) {
        serial_write("ANGOS X86 USER PROCESS SCHEDULER FAIL\r\n");
        return;
    }
    serial_write("ANGOS X86 USER PROCESS SCHEDULER PASS\r\n");
    __asm__ volatile("sti" ::: "memory");
    u64 start = arch_timer_ticks();
    unsigned int remaining = 10000000;

    while (remaining-- && arch_timer_ticks() - start < 10)
        __asm__ volatile("pause");

    __asm__ volatile("cli" ::: "memory");
    if (arch_timer_ticks() - start < 10) {
        serial_write("ANGOS X86 TIMER FAIL\r\n");
        return;
    }

    serial_write("ANGOS X86 TIMER PASS\r\n");
}
