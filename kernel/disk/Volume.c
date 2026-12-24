#include <types.h>
#include <string.h>
#include <diagnostics.h>
#include <disk.h>
#include <block.h>
#include <FS.h>
#include <vfs.h>
#include <Volume.h>
#include "../fs/FATCore.h"

#define VOLUME_DISK_COUNT 4U
#define VOLUME_PARTITION_COUNT 4U
#define MBR_PARTITION_TABLE_OFFSET 446U
#define MBR_ENTRY_SIZE 16U
#define MBR_SIGNATURE_OFFSET 510U
#define MBR_EXTENDED_CHS 0x05U
#define MBR_EXTENDED_LBA 0x0FU
#define MBR_LINUX_EXTENDED 0x85U
#define MBR_GPT_PROTECTIVE 0xEEU

static u32 volume_read_u32(const u8 *data) {
    return (u32)data[0] |
        ((u32)data[1] << 8) |
        ((u32)data[2] << 16) |
        ((u32)data[3] << 24);
}

static FS volume_fs_from_bits(u8 bits) {
    if (bits == FAT_NATIVE_FAT8)
        return fat8;
    if (bits == FAT_NATIVE_FAT12)
        return fat12;
    if (bits == FAT_NATIVE_FAT16)
        return fat16;
    if (bits == FAT_NATIVE_FAT32)
        return fat32;
    return none;
}

static bool volume_partition_type_supported(u8 type) {
    return type != 0 && type != MBR_EXTENDED_CHS &&
        type != MBR_EXTENDED_LBA && type != MBR_LINUX_EXTENDED &&
        type != MBR_GPT_PROTECTIVE;
}

static bool volume_slot_mounted(unsigned int volume) {
    if (!volumes || volume >= LETTERS)
        return false;
    unsigned int disk = volumes[volume].disk;
    unsigned int partition = volumes[volume].partition;
    if (disk >= VOLUME_DISK_COUNT || partition >= VOLUME_PARTITION_COUNT || !disktable)
        return false;
    FS type = disktable[disk].parts[partition].fs;
    return type == fat8 || type == fat12 || type == fat16 || type == fat32;
}

bool volume_mount_partition(unsigned int disk, unsigned int partition, unsigned int *volume_out) {
    if (!disktable || !volumes || disk >= VOLUME_DISK_COUNT ||
        partition >= VOLUME_PARTITION_COUNT || !volume_out)
        return false;

    partinfo *part = &disktable[disk].parts[partition];
    if (part->loc == 0 || part->size == 0 ||
        (part->fs != fat8 && part->fs != fat12 && part->fs != fat16 && part->fs != fat32))
        return false;

    fat_native_volume native;
    if (!fat_native_mount(&native, disk, partition) ||
        volume_fs_from_bits(native.fat_bits) != part->fs)
        return false;

    for (unsigned int volume = 0; volume < LETTERS; ++volume) {
        if (volume_slot_mounted(volume) && volumes[volume].disk == disk &&
            volumes[volume].partition == partition) {
            *volume_out = volume;
            return true;
        }
    }

    for (unsigned int volume = 0; volume < LETTERS; ++volume) {
        if (volumes[volume].disk >= VOLUME_DISK_COUNT) {
            volumes[volume].disk = disk;
            volumes[volume].partition = partition;
            *volume_out = volume;
            diagnostics_log("Volume: partition assigned a drive letter.");
            return true;
        }
    }

    diagnostics_log("Volume: no free drive letters remain.");
    return false;
}

void volume_manager_scan(void) {
    if (!disktable || !volumes)
        return;

    for (unsigned int volume = 0; volume < LETTERS; ++volume) {
        volumes[volume].disk = VOLUME_DISK_COUNT;
        volumes[volume].partition = 0;
    }

    for (unsigned int disk = 0; disk < VOLUME_DISK_COUNT; ++disk) {
        if (disktable[disk].blocks == 0)
            continue;

        u8 mbr[SECTOR_SIZE];
        u32 block_id = 0;
        block_device_info device_info;
        if (!disk_block_device_id(disk, &block_id) ||
            !block_get_info(block_id, &device_info) ||
            device_info.sector_size != SECTOR_SIZE ||
            !block_read(block_id, 0, 1, mbr) ||
            mbr[MBR_SIGNATURE_OFFSET] != 0x55 ||
            mbr[MBR_SIGNATURE_OFFSET + 1] != 0xAA) {
            diagnostics_log("Volume: disk has no readable MBR partition table.");
            continue;
        }

        bool candidate[VOLUME_PARTITION_COUNT] = {false, false, false, false};
        bool rejected[VOLUME_PARTITION_COUNT] = {false, false, false, false};
        u64 starts[VOLUME_PARTITION_COUNT] = {0, 0, 0, 0};
        u64 ends[VOLUME_PARTITION_COUNT] = {0, 0, 0, 0};

        for (unsigned int partition = 0; partition < VOLUME_PARTITION_COUNT; ++partition) {
            const u8 *entry = &mbr[MBR_PARTITION_TABLE_OFFSET + partition * MBR_ENTRY_SIZE];
            u8 boot_flag = entry[0];
            u8 type = entry[4];
            u32 start_lba = volume_read_u32(&entry[8]);
            u32 sector_count = volume_read_u32(&entry[12]);
            u64 end_lba = (u64)start_lba + (u64)sector_count;

            if ((boot_flag != 0x00 && boot_flag != 0x80) ||
                !volume_partition_type_supported(type) ||
                start_lba == 0 || sector_count == 0 ||
                end_lba > 0x100000000ULL ||
                end_lba > disktable[disk].blocks)
                continue;

            candidate[partition] = true;
            starts[partition] = start_lba;
            ends[partition] = end_lba;
        }

        for (unsigned int left = 0; left < VOLUME_PARTITION_COUNT; ++left) {
            if (!candidate[left])
                continue;
            for (unsigned int right = left + 1; right < VOLUME_PARTITION_COUNT; ++right) {
                if (!candidate[right])
                    continue;
                if (starts[left] < ends[right] && starts[right] < ends[left]) {
                    rejected[left] = true;
                    rejected[right] = true;
                }
            }
        }

        for (unsigned int partition = 0; partition < VOLUME_PARTITION_COUNT; ++partition) {
            if (!candidate[partition] || rejected[partition])
                continue;

            partinfo *part = &disktable[disk].parts[partition];
            part->loc = starts[partition];
            part->size = ends[partition] - starts[partition];
            part->fs = none;
            part->fsdata = 0;

            fat_native_volume native;
            if (!fat_native_mount(&native, disk, partition))
                continue;

            part->fs = volume_fs_from_bits(native.fat_bits);
            unsigned int assigned_volume = LETTERS;
            if (part->fs != none)
                volume_mount_partition(disk, partition, &assigned_volume);
        }
    }
}

bool volume_get_info(unsigned int volume, volume_info *info) {
    if (!info || !volume_slot_mounted(volume))
        return false;

    unsigned int disk = volumes[volume].disk;
    unsigned int partition = volumes[volume].partition;
    partinfo *part = &disktable[disk].parts[partition];
    fat_native_volume native;
    if (!fat_native_mount(&native, disk, partition) ||
        volume_fs_from_bits(native.fat_bits) != part->fs)
        return false;

    volume_info result;
    memset(&result, 0, sizeof(result));
    result.letter = (char)('A' + volume);
    result.disk = disk;
    result.partition = partition;
    result.filesystem = part->fs;
    result.start_lba = part->loc;
    result.total_sectors = native.volume_sectors;
    result.total_bytes = (u64)native.volume_sectors * native.bytes_per_sector;
    result.cluster_count = native.cluster_count;
    result.bytes_per_sector = native.bytes_per_sector;
    result.sectors_per_cluster = native.sectors_per_cluster;
    *info = result;
    return true;
}

bool volume_unmount(unsigned int volume) {
    if (!volume_slot_mounted(volume) || fs_volume_busy(volume))
        return false;

    if (!vfs_unmount_volume(volume))
        return false;

    u32 block_id = 0;
    unsigned int disk = volumes[volume].disk;
    if (!disk_block_device_id(disk, &block_id) || !block_flush(block_id)) {
        vfs_mount_volume(volume);
        return false;
    }

    fs_volume_invalidate(volume);
    volumes[volume].disk = VOLUME_DISK_COUNT;
    volumes[volume].partition = 0;
    diagnostics_log("Volume: volume safely unmounted.");
    return true;
}

unsigned int volume_count(void) {
    unsigned int count = 0;
    for (unsigned int volume = 0; volume < LETTERS; ++volume) {
        if (volume_slot_mounted(volume))
            ++count;
    }
    return count;
}
