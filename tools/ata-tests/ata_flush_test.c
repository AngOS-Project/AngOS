#include <types.h>
#include <disk.h>
#include <string.h>
#include <FAT.h>

extern int printf(const char *format, ...);

static u16 identify_words[256];
static u32 identify_index;
static bool identify_active;
static u8 status_value = 0x40;
static unsigned int selected_drive;
static u8 failed_flush_mask;
static u8 failed_ext_mask;
static bool flush_timeout_enabled;
static u8 last_flush_command[4];
static u32 flush_count[4];
static char diagnostic_message[128];
static int failures;

static void check(bool condition, const char *name) {
    if (condition)
        printf("PASS %s\n", name);
    else {
        printf("FAIL %s\n", name);
        ++failures;
    }
}

static bool contains_text(const char *text, const char *needle) {
    if (!text || !needle || !needle[0])
        return false;

    for (u32 i = 0; text[i]; ++i) {
        u32 j = 0;
        while (needle[j] && text[i + j] == needle[j])
            ++j;
        if (!needle[j])
            return true;
    }

    return false;
}

void diagnostics_log(const char *message) {
    u32 i = 0;

    if (!message)
        message = "";

    while (i < sizeof(diagnostic_message) - 1 && message[i]) {
        diagnostic_message[i] = message[i];
        ++i;
    }

    diagnostic_message[i] = '\0';
}

int fat_detect(unsigned int disk) {
    (void)disk;
    return 0;
}

bool fat_setup(unsigned int disk, unsigned int partition) {
    (void)disk;
    (void)partition;
    return false;
}

u8 ata_test_inb(u16 port) {
    if (port == 0x1F7)
        return status_value;

    if (port == 0x1F4 || port == 0x1F5)
        return 0;

    return 0x40;
}

void ata_test_outb(u16 port, u8 value) {
    if (port == 0x1F6) {
        selected_drive = (value & 0x10U) ? 1U : 0U;
        status_value = 0x40;
        return;
    }

    if (port != 0x1F7)
        return;

    if (value == 0xEC) {
        identify_index = 0;
        identify_active = true;
        status_value = 0x48;
        return;
    }

    if (value == 0xEA || value == 0xE7) {
        if (selected_drive < 4) {
            last_flush_command[selected_drive] = value;
            ++flush_count[selected_drive];
        }

        if (flush_timeout_enabled) {
            status_value = 0x80;
        } else if (
            (value == 0xEA && (failed_ext_mask & (1U << selected_drive))) ||
            (value == 0xE7 && (failed_flush_mask & (1U << selected_drive)))
        ) {
            status_value = 0x41;
        } else {
            status_value = 0x40;
        }
    }
}

u16 ata_test_inw(u16 port) {
    if (port != 0x1F0 || !identify_active || identify_index >= 256)
        return 0;

    u16 value = identify_words[identify_index++];

    if (identify_index == 256) {
        identify_active = false;
        status_value = 0x40;
    }

    return value;
}

void ata_test_outw(u16 port, u16 value) {
    (void)port;
    (void)value;
}

static void reset_mock(void) {
    identify_index = 0;
    identify_active = false;
    status_value = 0x40;
    selected_drive = 0;
    failed_flush_mask = 0;
    failed_ext_mask = 0;
    flush_timeout_enabled = false;

    memset(identify_words, 0, sizeof(identify_words));
    memset(last_flush_command, 0, sizeof(last_flush_command));
    memset(flush_count, 0, sizeof(flush_count));
    memset(diagnostic_message, 0, sizeof(diagnostic_message));
}

static void configure_device(u16 flush_support, bool write_cache_enabled) {
    memset(identify_words, 0, sizeof(identify_words));

    identify_words[49] = 0x0200;
    identify_words[83] = (u16)(0x4400U | flush_support);
    identify_words[86] = flush_support;
    identify_words[87] = 0x4000;
    identify_words[85] = write_cache_enabled ? 0x0020 : 0;
    identify_words[100] = 4096;
}

static bool probe_drive(unsigned int drive) {
    u64 blocks = 0;
    return disk_probe(drive, &blocks) && blocks == 4096;
}

int main(void) {
    reset_mock();
    configure_device(0x3000, true);

    check(probe_drive(0), "detect drive with extended flush support");
    check(disk_flush_all() == 0, "extended cache flush succeeds");
    check(last_flush_command[0] == 0xEA,
          "extended flush command is preferred");

    reset_mock();
    configure_device(0x1000, true);

    check(probe_drive(0), "detect drive with standard flush support");
    check(disk_flush_all() == 0, "standard cache flush succeeds");
    check(last_flush_command[0] == 0xE7,
          "standard flush command is selected");

    reset_mock();
    configure_device(0x3000, false);

    check(probe_drive(0), "detect drive with write cache disabled");
    check(disk_flush_all() == 0, "disabled write cache needs no flush");
    check(flush_count[0] == 0, "no flush command sent when cache is disabled");

    reset_mock();
    configure_device(0, true);

    check(probe_drive(0), "detect drive without flush support");
    check(disk_flush_all() == 1, "unsupported flush is reported as failure");
    check(flush_count[0] == 0, "unsupported flush command is not issued");

    reset_mock();
    configure_device(0x3000, true);
    failed_ext_mask = 1U;

    check(probe_drive(0), "detect drive for extended flush fallback");
    check(disk_flush_all() == 0, "standard command recovers from extended flush failure");
    check(last_flush_command[0] == 0xE7 && flush_count[0] == 2,
          "standard flush is attempted after extended flush failure");

    reset_mock();
    configure_device(0x1000, true);
    failed_flush_mask = 1U;

    check(probe_drive(0), "detect drive for ATA error test");
    check(disk_flush_all() == 1, "ATA error status causes flush failure");
    check(contains_text(diagnostic_message,
          "cached writes could not be flushed"),
          "ATA flush failure is recorded in diagnostics");

    reset_mock();
    configure_device(0x1000, true);
    flush_timeout_enabled = true;

    check(probe_drive(0), "detect drive for flush timeout test");
    check(disk_flush_all() == 1, "flush timeout is reported as failure");

    reset_mock();
    configure_device(0x3000, true);

    check(probe_drive(0), "detect first drive for multi-drive test");
    check(probe_drive(1), "detect second drive for multi-drive test");
    check(disk_flush_all() == 0, "all detected drives flush successfully");
    check(flush_count[0] == 1 && flush_count[1] == 1,
          "each detected drive receives an independent flush");

    printf("%s: %d failed checks\n",
           failures ? "FAILED" : "ALL ATA FLUSH TESTS PASSED",
           failures);

    return failures ? 1 : 0;
}
