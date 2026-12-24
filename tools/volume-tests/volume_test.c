#include <assert.h>
#include <string.h>
#include <types.h>
#include <disk.h>
#include <block.h>
#include <Volume.h>
#include <vfs.h>
#include <FS.h>
#include "FATCore.h"

#define TEST_SECTORS 4096U
#define TEST_ENTRY_OFFSET 446U
#define TEST_ENTRY_SIZE 16U

static u8 disk_image[TEST_SECTORS][SECTOR_SIZE];
static diskdata disk_table[4];
static volume_t volume_table[LETTERS];
diskdata *disktable = disk_table;
volume_t *volumes = volume_table;

static void write_u32(u8 *data, u32 value) {
    for (u32 i = 0; i < 4; ++i)
        data[i] = (u8)(value >> (i * 8));
}

static void write_u64(u8 *data, u64 value) {
    for (u32 i = 0; i < 8; ++i)
        data[i] = (u8)(value >> (i * 8));
}

static u32 crc32(const u8 *data, size_t length) {
    u32 crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (u32 bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
    return ~crc;
}

static void set_partition(u8 *table, u32 index, u8 type,
                          u32 start, u32 count) {
    u8 *entry = table + TEST_ENTRY_OFFSET + index * TEST_ENTRY_SIZE;
    memset(entry, 0, TEST_ENTRY_SIZE);
    entry[4] = type;
    write_u32(entry + 8, start);
    write_u32(entry + 12, count);
}

bool disk_block_device_id(unsigned int disk, u32 *id) {
    if (disk != 0 || !id)
        return false;
    *id = 0;
    return true;
}

bool block_get_info(u32 id, block_device_info *info) {
    if (id != 0 || !info)
        return false;
    info->id = 0;
    info->sector_count = TEST_SECTORS;
    info->sector_size = SECTOR_SIZE;
    info->present = true;
    return true;
}

bool block_read(u32 id, u64 lba, u32 count, void *buffer) {
    if (id != 0 || !buffer || !count || lba >= TEST_SECTORS ||
        count > TEST_SECTORS - lba)
        return false;
    memcpy(buffer, disk_image[lba], (size_t)count * SECTOR_SIZE);
    return true;
}

bool disk_read_sector(u64 lba, void *buffer, unsigned int disk) {
    return disk == 0 && block_read(0, lba, 1, buffer);
}

bool block_flush(u32 id) {
    return id == 0;
}

bool vfs_unmount_volume(unsigned int volume) {
    (void)volume;
    return true;
}

bool vfs_mount_volume(unsigned int volume) {
    (void)volume;
    return true;
}

bool fs_volume_busy(unsigned int volume) {
    (void)volume;
    return false;
}

void fs_volume_invalidate(unsigned int volume) {
    (void)volume;
}

void diagnostics_log(const char *message) {
    (void)message;
}

bool fat_native_mount(fat_native_volume *volume, unsigned int disk,
                      unsigned int partition) {
    if (!volume || disk != 0 || partition >= 4 ||
        !disktable[disk].parts[partition].loc ||
        !disktable[disk].parts[partition].size)
        return false;
    memset(volume, 0, sizeof(*volume));
    volume->disk = disk;
    volume->partition = partition;
    volume->fat_bits = FAT_NATIVE_FAT16;
    volume->volume_sectors =
        (u32)disktable[disk].parts[partition].size;
    volume->bytes_per_sector = SECTOR_SIZE;
    volume->sectors_per_cluster = 1;
    volume->cluster_count = 100;
    return true;
}

static void reset_disk(void) {
    memset(disk_image, 0, sizeof(disk_image));
    memset(disk_table, 0, sizeof(disk_table));
    memset(volume_table, 0, sizeof(volume_table));
    disk_table[0].blocks = TEST_SECTORS;
    for (u32 i = 0; i < LETTERS; ++i)
        volume_table[i].disk = 4;
}

static void test_extended_mbr(void) {
    reset_disk();
    u8 *mbr = disk_image[0];
    mbr[510] = 0x55;
    mbr[511] = 0xAA;
    set_partition(mbr, 0, 0x06, 10, 100);
    set_partition(mbr, 1, 0x0F, 200, 500);

    u8 *first_ebr = disk_image[200];
    first_ebr[510] = 0x55;
    first_ebr[511] = 0xAA;
    set_partition(first_ebr, 0, 0x06, 1, 100);
    set_partition(first_ebr, 1, 0x0F, 200, 300);

    u8 *second_ebr = disk_image[400];
    second_ebr[510] = 0x55;
    second_ebr[511] = 0xAA;
    set_partition(second_ebr, 0, 0x06, 1, 100);

    volume_manager_scan();
    assert(volume_count() == 3);

    volume_info info;
    assert(volume_get_info(0, &info) && info.start_lba == 10);
    assert(volume_get_info(1, &info) && info.start_lba == 201);
    assert(volume_get_info(2, &info) && info.start_lba == 401);

    set_partition(second_ebr, 1, 0x0F, 200, 300);
    volume_manager_scan();
    assert(volume_count() == 3);
}

static void set_gpt_entry(u8 *entry, u64 first, u64 last, u8 type) {
    memset(entry, 0, 128);
    entry[0] = type;
    write_u64(entry + 32, first);
    write_u64(entry + 40, last);
}

static void test_gpt(void) {
    reset_disk();
    u8 *mbr = disk_image[0];
    mbr[510] = 0x55;
    mbr[511] = 0xAA;
    set_partition(mbr, 0, 0xEE, 1, TEST_SECTORS - 1);

    u8 *entries = disk_image[2];
    set_gpt_entry(entries, 34, 100, 1);
    set_gpt_entry(entries + 128, 200, 300, 2);

    u8 *header = disk_image[1];
    memcpy(header, "EFI PART", 8);
    write_u32(header + 8, 0x00010000U);
    write_u32(header + 12, 92);
    write_u64(header + 24, 1);
    write_u64(header + 32, TEST_SECTORS - 1);
    write_u64(header + 40, 34);
    write_u64(header + 48, TEST_SECTORS - 2);
    write_u64(header + 72, 2);
    write_u32(header + 80, 2);
    write_u32(header + 84, 128);
    write_u32(header + 88, crc32(entries, 256));
    write_u32(header + 16, 0);
    write_u32(header + 16, crc32(header, 92));

    volume_manager_scan();
    assert(volume_count() == 2);

    volume_info info;
    assert(volume_get_info(0, &info) && info.start_lba == 34);
    assert(volume_get_info(1, &info) && info.start_lba == 200);

    header[16] ^= 1;
    volume_manager_scan();
    assert(volume_count() == 0);
}

int main(void) {
    test_extended_mbr();
    test_gpt();
    return 0;
}
