#include <types.h>
#include <string.h>
#include <stdlib.h>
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

static FS volume_fs_from_bits(u8 bits);

static u64 volume_read_u64(const u8 *data) {
    return (u64)volume_read_u32(data) |
        ((u64)volume_read_u32(data + 4) << 32);
}

static u32 volume_crc32(const u8 *data, size_t length) {
    u32 crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (u32 bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
    return ~crc;
}

static bool volume_probe_partition(
    unsigned int disk,
    unsigned int partition,
    u64 start,
    u64 end
) {
    if (partition >= VOLUME_PARTITION_COUNT || start == 0 || end <= start)
        return false;

    partinfo *part = &disktable[disk].parts[partition];
    part->loc = start;
    part->size = end - start;
    part->fs = none;
    part->fsdata = 0;

    fat_native_volume native;
    if (!fat_native_mount(&native, disk, partition)) {
        memset(part, 0, sizeof(*part));
        return false;
    }

    part->fs = volume_fs_from_bits(native.fat_bits);
    if (part->fs == none) {
        memset(part, 0, sizeof(*part));
        return false;
    }
    unsigned int assigned_volume = LETTERS;
    return volume_mount_partition(disk, partition, &assigned_volume);
}

static bool volume_scan_gpt(unsigned int disk, u32 block_id) {
    u8 header[SECTOR_SIZE];
    if (!block_read(block_id, 1, 1, header) ||
        memcmp(header, "EFI PART", 8) != 0)
        return false;

    u32 revision = volume_read_u32(header + 8);
    u32 header_size = volume_read_u32(header + 12);
    u32 stored_header_crc = volume_read_u32(header + 16);
    u64 current_lba = volume_read_u64(header + 24);
    u64 backup_lba = volume_read_u64(header + 32);
    u64 first_usable = volume_read_u64(header + 40);
    u64 last_usable = volume_read_u64(header + 48);
    u64 entries_lba = volume_read_u64(header + 72);
    u32 entry_count = volume_read_u32(header + 80);
    u32 entry_size = volume_read_u32(header + 84);
    u32 entries_crc = volume_read_u32(header + 88);

    if (revision < 0x00010000U || header_size < 92 ||
        header_size > SECTOR_SIZE || current_lba != 1 ||
        backup_lba >= disktable[disk].blocks || backup_lba == current_lba ||
        backup_lba <= last_usable ||
        first_usable < 2 || first_usable > last_usable ||
        last_usable >= disktable[disk].blocks ||
        entries_lba < 2 || entry_count == 0 || entry_count > 128 ||
        entry_size < 128 || entry_size > 512 || (entry_size & 7U))
        return false;

    u8 crc_header[SECTOR_SIZE];
    memcpy(crc_header, header, header_size);
    memset(crc_header + 16, 0, sizeof(u32));
    if (volume_crc32(crc_header, header_size) != stored_header_crc)
        return false;

    u64 entries_bytes = (u64)entry_count * entry_size;
    u64 sectors = (entries_bytes + SECTOR_SIZE - 1) / SECTOR_SIZE;
    if (!sectors || sectors > BLOCK_MAX_TRANSFER ||
        entries_lba >= disktable[disk].blocks ||
        sectors > disktable[disk].blocks - entries_lba ||
        entries_lba + sectors > first_usable ||
        entries_bytes > 65536U)
        return false;

    u8 *entries = malloc((size_t)sectors * SECTOR_SIZE);
    if (!entries)
        return false;
    if (!block_read(block_id, entries_lba, (u32)sectors, entries) ||
        volume_crc32(entries, (size_t)entries_bytes) != entries_crc) {
        free(entries);
        return false;
    }

    u64 starts[128];
    u64 ends[128];
    bool valid[128];
    memset(valid, 0, sizeof(valid));

    for (u32 i = 0; i < entry_count; ++i) {
        const u8 *entry = entries + (size_t)i * entry_size;
        bool empty_type = true;
        for (u32 byte = 0; byte < 16; ++byte) {
            if (entry[byte]) {
                empty_type = false;
                break;
            }
        }
        if (empty_type)
            continue;

        u64 start = volume_read_u64(entry + 32);
        u64 last = volume_read_u64(entry + 40);
        if (start < first_usable || last < start || last > last_usable)
            continue;
        starts[i] = start;
        ends[i] = last + 1;
        valid[i] = true;
    }

    for (u32 left = 0; left < entry_count; ++left) {
        if (!valid[left])
            continue;
        for (u32 right = left + 1; right < entry_count; ++right) {
            if (valid[right] && starts[left] < ends[right] &&
                starts[right] < ends[left]) {
                valid[left] = false;
                valid[right] = false;
            }
        }
    }

    u32 partition = 0;
    for (u32 i = 0; i < entry_count && partition < VOLUME_PARTITION_COUNT; ++i) {
        if (!valid[i])
            continue;
        if (volume_probe_partition(disk, partition, starts[i], ends[i]))
            ++partition;
    }

    free(entries);
    return true;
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

static bool volume_is_extended_type(u8 type) {
    return type == MBR_EXTENDED_CHS || type == MBR_EXTENDED_LBA ||
        type == MBR_LINUX_EXTENDED;
}

static bool volume_ranges_overlap(u64 first_start, u64 first_end,
                                  u64 second_start, u64 second_end) {
    return first_start < second_end && second_start < first_end;
}

static int volume_find_free_partition(unsigned int disk) {
    for (unsigned int i = 0; i < VOLUME_PARTITION_COUNT; ++i) {
        if (disktable[disk].parts[i].loc == 0 &&
            disktable[disk].parts[i].size == 0)
            return (int)i;
    }
    return -1;
}

static bool volume_partition_overlaps(
    unsigned int disk,
    u64 start,
    u64 end
) {
    for (unsigned int i = 0; i < VOLUME_PARTITION_COUNT; ++i) {
        const partinfo *part = &disktable[disk].parts[i];
        if (!part->loc || !part->size ||
            part->loc > 0xFFFFFFFFFFFFFFFFULL - part->size)
            continue;
        if (volume_ranges_overlap(start, end, part->loc, part->loc + part->size))
            return true;
    }
    return false;
}

static void volume_scan_ebr(
    unsigned int disk,
    u64 extended_start,
    u64 extended_end,
    const u64 *primary_starts,
    const u64 *primary_ends,
    const bool *primary_valid
) {
    u64 current_ebr = extended_start;
    u64 visited[128];
    u64 logical_starts[128];
    u64 logical_ends[128];
    u32 visited_count = 0;
    u32 logical_seen_count = 0;

    while (visited_count < 128) {
        if (current_ebr < extended_start || current_ebr >= extended_end ||
            current_ebr >= disktable[disk].blocks ||
            volume_partition_overlaps(disk, current_ebr, current_ebr + 1))
            break;
        bool ebr_overlaps_primary = false;
        for (u32 i = 0; i < VOLUME_PARTITION_COUNT; ++i) {
            if (primary_valid[i] &&
                volume_ranges_overlap(current_ebr, current_ebr + 1,
                                      primary_starts[i], primary_ends[i])) {
                ebr_overlaps_primary = true;
                break;
            }
        }
        if (ebr_overlaps_primary)
            break;
        bool ebr_overlaps_logical = false;
        for (u32 i = 0; i < logical_seen_count; ++i) {
            if (volume_ranges_overlap(current_ebr, current_ebr + 1,
                                      logical_starts[i], logical_ends[i])) {
                ebr_overlaps_logical = true;
                break;
            }
        }
        if (ebr_overlaps_logical)
            break;

        bool repeated = false;
        for (u32 i = 0; i < visited_count; ++i) {
            if (visited[i] == current_ebr) {
                repeated = true;
                break;
            }
        }
        if (repeated)
            break;
        visited[visited_count++] = current_ebr;

        u8 ebr[SECTOR_SIZE];
        if (!disk_read_sector(current_ebr, ebr, disk) ||
            ebr[MBR_SIGNATURE_OFFSET] != 0x55 ||
            ebr[MBR_SIGNATURE_OFFSET + 1] != 0xAA)
            break;

        const u8 *logical = &ebr[MBR_PARTITION_TABLE_OFFSET];
        u8 logical_type = logical[4];
        u32 logical_offset = volume_read_u32(&logical[8]);
        u32 logical_sector_count = volume_read_u32(&logical[12]);
        u8 logical_boot = logical[0];
        if ((logical_boot == 0x00 || logical_boot == 0x80) &&
            volume_partition_type_supported(logical_type) &&
            !volume_is_extended_type(logical_type) &&
            logical_offset && logical_sector_count) {
            u64 logical_start = current_ebr + (u64)logical_offset;
            u64 logical_end = logical_start + (u64)logical_sector_count;
            bool overlaps_previous = volume_partition_overlaps(
                disk, logical_start, logical_end);
            for (u32 i = 0; i < VOLUME_PARTITION_COUNT; ++i) {
                if (primary_valid[i] &&
                    volume_ranges_overlap(logical_start, logical_end,
                                          primary_starts[i], primary_ends[i]))
                    overlaps_previous = true;
            }
            for (u32 i = 0; i < logical_seen_count; ++i) {
                if (volume_ranges_overlap(logical_start, logical_end,
                                          logical_starts[i], logical_ends[i]))
                    overlaps_previous = true;
            }
            if (logical_start > current_ebr && logical_end > logical_start &&
                logical_start >= extended_start && logical_end <= extended_end &&
                logical_end <= disktable[disk].blocks && !overlaps_previous) {
                logical_starts[logical_seen_count] = logical_start;
                logical_ends[logical_seen_count] = logical_end;
                ++logical_seen_count;
                int slot = volume_find_free_partition(disk);
                if (slot >= 0)
                    volume_probe_partition(disk, (unsigned int)slot,
                                           logical_start, logical_end);
            }
        }

        const u8 *link = logical + MBR_ENTRY_SIZE;
        u8 link_boot = link[0];
        u8 link_type = link[4];
        u32 link_offset = volume_read_u32(&link[8]);
        u32 link_count = volume_read_u32(&link[12]);
        if ((link_boot != 0x00 && link_boot != 0x80) ||
            !volume_is_extended_type(link_type) ||
            !link_offset || !link_count)
            break;

        u64 next_ebr = extended_start + (u64)link_offset;
        u64 link_end = next_ebr + (u64)link_count;
        if (next_ebr <= extended_start || link_end <= next_ebr ||
            next_ebr < extended_start || link_end > extended_end ||
            link_end > disktable[disk].blocks)
            break;
        current_ebr = next_ebr;
    }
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

        memset(disktable[disk].parts, 0, sizeof(disktable[disk].parts));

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

        bool protective_gpt = false;
        for (unsigned int partition = 0; partition < VOLUME_PARTITION_COUNT; ++partition) {
            const u8 *entry = &mbr[MBR_PARTITION_TABLE_OFFSET + partition * MBR_ENTRY_SIZE];
            if (entry[4] == MBR_GPT_PROTECTIVE) {
                protective_gpt = true;
                break;
            }
        }
        if (protective_gpt) {
            if (!volume_scan_gpt(disk, block_id))
                diagnostics_log("Volume: GPT metadata failed validation.");
            continue;
        }

        bool candidate[VOLUME_PARTITION_COUNT] = {false, false, false, false};
        bool rejected[VOLUME_PARTITION_COUNT] = {false, false, false, false};
        u64 starts[VOLUME_PARTITION_COUNT] = {0, 0, 0, 0};
        u64 ends[VOLUME_PARTITION_COUNT] = {0, 0, 0, 0};
        u64 extended_start = 0;
        u64 extended_end = 0;

        for (unsigned int partition = 0; partition < VOLUME_PARTITION_COUNT; ++partition) {
            const u8 *entry = &mbr[MBR_PARTITION_TABLE_OFFSET + partition * MBR_ENTRY_SIZE];
            u8 boot_flag = entry[0];
            u8 type = entry[4];
            u32 start_lba = volume_read_u32(&entry[8]);
            u32 sector_count = volume_read_u32(&entry[12]);
            u64 end_lba = (u64)start_lba + (u64)sector_count;

            if (boot_flag != 0x00 && boot_flag != 0x80)
                continue;
            if (volume_is_extended_type(type)) {
                if (start_lba && sector_count && end_lba > start_lba &&
                    end_lba <= disktable[disk].blocks && !extended_start) {
                    extended_start = start_lba;
                    extended_end = end_lba;
                }
                continue;
            }
            if (!volume_partition_type_supported(type) ||
                start_lba == 0 || sector_count == 0 ||
                end_lba > 0x100000000ULL ||
                end_lba > disktable[disk].blocks)
                continue;

            candidate[partition] = true;
            starts[partition] = start_lba;
            ends[partition] = end_lba;
        }

        if (extended_start) {
            for (unsigned int partition = 0; partition < VOLUME_PARTITION_COUNT; ++partition) {
                if (candidate[partition] &&
                    volume_ranges_overlap(starts[partition], ends[partition],
                                          extended_start, extended_end))
                    rejected[partition] = true;
            }
        }

        for (unsigned int left = 0; left < VOLUME_PARTITION_COUNT; ++left) {
            if (!candidate[left])
                continue;
            for (unsigned int right = left + 1; right < VOLUME_PARTITION_COUNT; ++right) {
                if (!candidate[right])
                    continue;
                if (volume_ranges_overlap(starts[left], ends[left],
                                          starts[right], ends[right])) {
                    rejected[left] = true;
                    rejected[right] = true;
                }
            }
        }

        for (unsigned int partition = 0; partition < VOLUME_PARTITION_COUNT; ++partition) {
            if (!candidate[partition] || rejected[partition])
                continue;
            volume_probe_partition(disk, partition, starts[partition], ends[partition]);
        }

        if (extended_start && extended_end > extended_start) {
            bool primary_valid[VOLUME_PARTITION_COUNT];
            for (unsigned int partition = 0;
                 partition < VOLUME_PARTITION_COUNT; ++partition)
                primary_valid[partition] =
                    candidate[partition] && !rejected[partition];
            volume_scan_ebr(disk, extended_start, extended_end,
                            starts, ends, primary_valid);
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
