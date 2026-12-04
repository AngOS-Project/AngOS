#include <types.h>
#include <disk.h>
#include <string.h>
#include "FATCore.h"
#include "FATNode.h"
#include "FATCheck.h"
#include "FATFormat.h"

extern int printf(const char *format, ...);

#define IMAGE_SECTORS 70000U

static u8 image[IMAGE_SECTORS][SECTOR_SIZE];
static diskdata disks[4];
static volume_t volume_table[LETTERS];
static bool busy_state;
static u32 invalidation_count;

diskdata *disktable = disks;
volume_t *volumes = volume_table;

static int require(bool condition, const char *name) {
    if (!condition) {
        printf("FAIL: %s\n", name);
        return 0;
    }

    printf("PASS: %s\n", name);
    return 1;
}

bool disk_read_sector(u64 lba, void *buffer, unsigned int disk) {
    if (!buffer || disk != 0 || lba >= IMAGE_SECTORS)
        return false;

    memcpy(buffer, image[lba], SECTOR_SIZE);
    return true;
}

bool disk_write_sector(u64 lba, const void *buffer, unsigned int disk) {
    if (!buffer || disk != 0 || lba >= IMAGE_SECTORS)
        return false;

    memcpy(image[lba], buffer, SECTOR_SIZE);
    return true;
}

u32 disk_flush_all(void) {
    return 0;
}

bool fs_volume_busy(unsigned int volume) {
    return busy_state && volume == 0;
}

void fs_volume_invalidate(unsigned int volume) {
    if (volume < LETTERS)
        ++invalidation_count;
}

static void reset_partition(u64 sectors) {
    memset(disks, 0, sizeof(disks));
    memset(volume_table, 0, sizeof(volume_table));

    disks[0].blocks = IMAGE_SECTORS;
    disks[0].parts[0].loc = 1;
    disks[0].parts[0].size = sectors;
    disks[0].parts[0].fs = none;

    for (u32 i = 0; i < LETTERS; ++i)
        volume_table[i].disk = 4U;

    busy_state = false;
    invalidation_count = 0;
}

static void assign_volume(void) {
    volume_table[0].disk = 0;
    volume_table[0].partition = 0;
}

static void put16(u8 *data, u16 value) {
    data[0] = (u8)value;
    data[1] = (u8)(value >> 8);
}

static void put32(u8 *data, u32 value) {
    data[0] = (u8)value;
    data[1] = (u8)(value >> 8);
    data[2] = (u8)(value >> 16);
    data[3] = (u8)(value >> 24);
}

static u32 get32(const u8 *data) {
    return (u32)data[0] |
        ((u32)data[1] << 8) |
        ((u32)data[2] << 16) |
        ((u32)data[3] << 24);
}

static void format_options(fat_format_options *options, u8 bits) {
    memset(options, 0, sizeof(*options));
    options->fat_bits = bits;
    memcpy(options->label, "ANGOS", 6);
    options->confirmation = FAT_FORMAT_CONFIRMATION;
}

static int format_and_check(u8 bits, u64 sectors, const char *name) {
    fat_format_options options;
    format_options(&options, bits);
    reset_partition(sectors);

    volume_table[0].disk = 0;
    volume_table[0].partition = 0;
    busy_state = true;

    int busy_result = fat_format_partition(0, 0, &options);
    int passed = require(
        busy_result == FAT_FORMAT_BUSY &&
        disks[0].parts[0].fs == none,
        "format refuses a busy volume"
    );

    busy_state = false;
    volume_table[0].disk = 4U;

    fat_format_options unconfirmed = options;
    unconfirmed.confirmation = 0;
    passed &= require(
        fat_format_partition(0, 0, &unconfirmed) ==
            FAT_FORMAT_CONFIRMATION_REQUIRED,
        "format requires explicit confirmation"
    );

    int result = fat_format_partition(0, 0, &options);
    passed &= require(result == FAT_FORMAT_OK, name);

    fat_native_volume mounted;
    passed &= require(
        fat_native_mount(&mounted, 0, 0) &&
        mounted.fat_bits == bits,
        "formatted volume mounts with the requested FAT type"
    );

    u8 boot_sector[SECTOR_SIZE];
    bool boot_read = disk_read_sector(1, boot_sector, 0);
    passed &= require(
        boot_read && get32(&boot_sector[28]) == 1U,
        "boot sector records the partition start LBA"
    );

    if (bits == FAT_NATIVE_FAT32) {
        u8 fat_sector[SECTOR_SIZE];
        bool fat_read = disk_read_sector(
            mounted.partition_lba + mounted.fat_start,
            fat_sector,
            0
        );
        passed &= require(
            fat_read &&
            get32(&fat_sector[4]) == 0x0FFFFFFFU &&
            get32(&fat_sector[8]) == 0x0FFFFFFFU,
            "FAT32 reserved entries and root cluster initialized"
        );
    }

    assign_volume();

    fat_check_report report;
    int check_result = fat_check_volume(0, &report);
    passed &= require(
        check_result == FAT_CHECK_CLEAN &&
        report.errors == 0 &&
        report.lost_clusters == 0 &&
        report.cross_linked_clusters == 0,
        "newly formatted volume passes integrity check"
    );

    return passed;
}

static int test_lost_cluster_repair(void) {
    fat_node_fs filesystem;
    if (!fat_node_mount(&filesystem, 0, 0))
        return require(false, "FAT16 repair fixture mounts");

    u32 first = 0;
    if (!fat_native_allocate_chain(&filesystem.volume, 2, &first))
        return require(false, "orphan cluster chain allocated");

    fat_check_report report;
    int result = fat_check_volume(0, &report);
    int passed = require(
        result == FAT_CHECK_ISSUES &&
        report.lost_clusters == 2,
        "checker detects unreferenced allocated clusters"
    );

    passed &= require(
        fat_repair_lost_clusters(0, 0, &report) == FAT_CHECK_INVALID,
        "repair rejects missing confirmation"
    );

    result = fat_repair_lost_clusters(
        0,
        FAT_REPAIR_CONFIRMATION,
        &report
    );

    passed &= require(
        result == FAT_CHECK_CLEAN &&
        report.repaired_clusters == 2 &&
        report.lost_clusters == 0,
        "confirmed repair reclaims only lost clusters"
    );

    result = fat_check_volume(0, &report);
    passed &= require(
        result == FAT_CHECK_CLEAN &&
        report.lost_clusters == 0,
        "repaired volume passes integrity check"
    );

    return passed;
}

static int test_mirror_detection(void) {
    fat_node_fs filesystem;
    if (!fat_node_mount(&filesystem, 0, 0))
        return require(false, "FAT16 mirror fixture mounts");

    u64 second_fat =
        filesystem.volume.partition_lba +
        filesystem.volume.fat_start +
        filesystem.volume.fat_sectors;

    u8 sector[SECTOR_SIZE];
    if (!disk_read_sector(second_fat, sector, 0))
        return require(false, "secondary FAT sector readable");

    sector[100] ^= 0x5AU;
    if (!disk_write_sector(second_fat, sector, 0))
        return require(false, "secondary FAT corruption fixture written");

    fat_check_report report;
    int result = fat_check_volume(0, &report);

    int passed = require(
        result == FAT_CHECK_ISSUES &&
        report.fat_mirror_mismatches != 0,
        "checker detects mirrored FAT differences"
    );

    passed &= require(
        fat_repair_lost_clusters(
            0,
            FAT_REPAIR_CONFIRMATION,
            &report
        ) == FAT_CHECK_UNSAFE,
        "lost-cluster repair refuses mismatched FAT copies"
    );

    return passed;
}

static int test_cross_link_detection(void) {
    fat_node_fs filesystem;
    if (!fat_node_mount(&filesystem, 0, 0))
        return require(false, "FAT16 cross-link fixture mounts");

    u32 cluster = 0;
    if (!fat_native_allocate_chain(&filesystem.volume, 1, &cluster))
        return require(false, "cross-link cluster allocated");

    u64 root_lba =
        filesystem.volume.partition_lba +
        filesystem.volume.root_start;

    u8 *first = &image[root_lba][32];
    u8 *second = &image[root_lba][64];

    memset(first, 0, 32);
    memcpy(first, "FIRST   TXT", 11);
    first[11] = 0x20;
    put16(first + 26, (u16)cluster);
    put32(first + 28, 1);

    memcpy(second, first, 32);
    memcpy(second, "SECOND  TXT", 11);

    fat_check_report report;
    int result = fat_check_volume(0, &report);

    int passed = require(
        result == FAT_CHECK_ISSUES &&
        report.cross_linked_clusters != 0,
        "checker detects cross-linked file chains"
    );

    passed &= require(
        fat_repair_lost_clusters(
            0,
            FAT_REPAIR_CONFIRMATION,
            &report
        ) == FAT_CHECK_UNSAFE,
        "repair refuses cross-linked filesystems"
    );

    return passed;
}

int main(void) {
    int passed = 1;

    memset(image, 0, sizeof(image));
    reset_partition(30000);
    passed &= format_and_check(FAT_NATIVE_FAT8, 30000, "FAT8 format");
    passed &= format_and_check(FAT_NATIVE_FAT12, 4000, "FAT12 format");
    passed &= format_and_check(FAT_NATIVE_FAT16, 68000, "FAT16 format");
    passed &= format_and_check(FAT_NATIVE_FAT32, 68000, "FAT32 format");

    passed &= format_and_check(FAT_NATIVE_FAT16, 68000, "FAT16 repair fixture format");
    passed &= test_lost_cluster_repair();
    passed &= format_and_check(FAT_NATIVE_FAT16, 68000, "FAT16 mirror fixture format");
    passed &= test_mirror_detection();
    passed &= format_and_check(FAT_NATIVE_FAT16, 68000, "FAT16 cross-link fixture format");
    passed &= test_cross_link_detection();

    printf("%s\n", passed
        ? "ALL PHASE 2 FILESYSTEM TESTS PASSED"
        : "PHASE 2 FILESYSTEM TESTS FAILED");

    return passed ? 0 : 1;
}
