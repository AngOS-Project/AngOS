#include <types.h>
#include <string.h>
#include <disk.h>
#include <FS.h>
#include "FATCore.h"
#include "FATFormat.h"

#define FAT_FORMAT_DISK_COUNT 4U
#define FAT_FORMAT_PARTITION_COUNT 4U
#define FAT_FORMAT_VOLUME_COUNT 26U
#define FAT_FORMAT_FAT_COUNT 2U
#define FAT_FORMAT_ROOT_ENTRIES 128U
#define FAT_FORMAT_FAT32_RESERVED 32U

typedef struct {
    u32 total_sectors;
    u32 fat_sectors;
    u32 root_sectors;
    u32 data_start;
    u32 cluster_count;
    u16 root_entries;
    u16 reserved_sectors;
    u8 sectors_per_cluster;
    u8 fat_count;
    u8 fat_bits;
} fat_format_geometry;

static void fat_format_put16(u8 *data, u16 value) {
    data[0] = (u8)value;
    data[1] = (u8)(value >> 8);
}

static void fat_format_put32(u8 *data, u32 value) {
    data[0] = (u8)value;
    data[1] = (u8)(value >> 8);
    data[2] = (u8)(value >> 16);
    data[3] = (u8)(value >> 24);
}

static u64 fat_format_fat_bytes(u8 bits, u32 cluster_count) {
    u64 entries = (u64)cluster_count + 2U;

    if (bits == FAT_NATIVE_FAT8)
        return entries;
    if (bits == FAT_NATIVE_FAT12)
        return (entries * 3U + 1U) / 2U;
    if (bits == FAT_NATIVE_FAT16)
        return entries * 2U;
    if (bits == FAT_NATIVE_FAT32)
        return entries * 4U;
    return 0;
}

static bool fat_format_cluster_count_valid(u8 bits, u32 clusters) {
    u32 last_cluster = clusters + 1U;

    if (bits == FAT_NATIVE_FAT8)
        return clusters != 0 && last_cluster < 0xF0U;
    if (bits == FAT_NATIVE_FAT12)
        return clusters < 4085U && last_cluster < 0xFF0U;
    if (bits == FAT_NATIVE_FAT16)
        return clusters >= 4085U && clusters < 65525U &&
            last_cluster < 0xFFF0U;
    if (bits == FAT_NATIVE_FAT32)
        return clusters >= 65525U && last_cluster < 0x0FFFFFF0U;

    return false;
}

static bool fat_format_geometry_for_cluster_size(
    u32 total_sectors,
    u8 bits,
    u8 sectors_per_cluster,
    fat_format_geometry *geometry
) {
    u16 reserved = bits == FAT_NATIVE_FAT32
        ? FAT_FORMAT_FAT32_RESERVED
        : 1U;
    u16 root_entries = bits == FAT_NATIVE_FAT32
        ? 0U
        : FAT_FORMAT_ROOT_ENTRIES;
    u32 root_sectors =
        ((u32)root_entries * 32U + SECTOR_SIZE - 1U) / SECTOR_SIZE;
    u8 fat_count = FAT_FORMAT_FAT_COUNT;
    u32 fat_sectors = 1U;
    u32 cluster_count = 0;
    u32 data_start = 0;
    bool stable = false;

    for (u32 iteration = 0; iteration < 32U; ++iteration) {
        u64 start = (u64)reserved +
            (u64)fat_count * fat_sectors + root_sectors;

        if (start >= total_sectors || start > 0xFFFFFFFFULL)
            return false;

        data_start = (u32)start;
        cluster_count = (total_sectors - data_start) / sectors_per_cluster;

        u64 bytes = fat_format_fat_bytes(bits, cluster_count);
        if (bytes == 0)
            return false;

        u64 required = (bytes + SECTOR_SIZE - 1U) / SECTOR_SIZE;
        if (required == fat_sectors) {
            stable = true;
            break;
        }

        if (required < fat_sectors) {
            stable = true;
            break;
        }

        if (required > 0xFFFFFFFFULL)
            return false;

        fat_sectors = (u32)required;
    }

    if (!stable || !fat_format_cluster_count_valid(bits, cluster_count))
        return false;

    if (bits != FAT_NATIVE_FAT32 && fat_sectors > 0xFFFFU)
        return false;

    if (fat_format_fat_bytes(bits, cluster_count) >
        (u64)fat_sectors * SECTOR_SIZE)
        return false;

    geometry->total_sectors = total_sectors;
    geometry->fat_sectors = fat_sectors;
    geometry->root_sectors = root_sectors;
    geometry->data_start = data_start;
    geometry->cluster_count = cluster_count;
    geometry->root_entries = root_entries;
    geometry->reserved_sectors = reserved;
    geometry->sectors_per_cluster = sectors_per_cluster;
    geometry->fat_count = fat_count;
    geometry->fat_bits = bits;
    return true;
}

static bool fat_format_geometry_build(
    u64 partition_sectors,
    const fat_format_options *options,
    fat_format_geometry *geometry
) {
    if (!options || !geometry ||
        partition_sectors == 0 ||
        partition_sectors > 0xFFFFFFFFULL)
        return false;

    u8 bits = options->fat_bits;
    if (bits != FAT_NATIVE_FAT8 &&
        bits != FAT_NATIVE_FAT12 &&
        bits != FAT_NATIVE_FAT16 &&
        bits != FAT_NATIVE_FAT32)
        return false;

    u32 total = (u32)partition_sectors;

    if (options->sectors_per_cluster != 0) {
        u8 spc = options->sectors_per_cluster;
        if (spc > 128U || (spc & (spc - 1U)) != 0)
            return false;

        return fat_format_geometry_for_cluster_size(
            total,
            bits,
            spc,
            geometry
        );
    }

    for (u16 spc = 1U; spc <= 128U; spc *= 2U) {
        if (fat_format_geometry_for_cluster_size(
                total,
                bits,
                (u8)spc,
                geometry))
            return true;
    }

    return false;
}

static bool fat_format_make_label(
    const char input[12],
    u8 output[11]
) {
    const char *source = input;
    u32 length = 0;

    while (length < 12U && source[length])
        ++length;

    if (length == 12U)
        return false;

    if (length == 0) {
        memcpy(output, "ANGOS       ", 11);
        return true;
    }

    for (u32 i = 0; i < 11U; ++i) {
        char value = i < length ? source[i] : ' ';

        if (value >= 'a' && value <= 'z')
            value = (char)(value - 'a' + 'A');

        bool valid = (value >= 'A' && value <= 'Z') ||
            (value >= '0' && value <= '9') ||
            value == ' ' || value == '_' || value == '-';

        if (!valid)
            return false;

        output[i] = (u8)value;
    }

    return true;
}

static void fat_format_build_boot(
    u8 boot[SECTOR_SIZE],
    unsigned int disk,
    unsigned int partition,
    u64 partition_lba,
    const fat_format_geometry *geometry,
    const u8 label[11]
) {
    memset(boot, 0, SECTOR_SIZE);

    boot[0] = 0xEB;
    boot[1] = 0x3C;
    boot[2] = 0x90;

    if (geometry->fat_bits == FAT_NATIVE_FAT8)
        memcpy(&boot[3], "ANGFAT8 ", 8);
    else
        memcpy(&boot[3], "ANGOS   ", 8);

    fat_format_put16(&boot[11], SECTOR_SIZE);
    boot[13] = geometry->sectors_per_cluster;
    fat_format_put16(&boot[14], geometry->reserved_sectors);
    boot[16] = geometry->fat_count;
    fat_format_put16(&boot[17], geometry->root_entries);
    boot[21] = 0xF8;
    fat_format_put32(&boot[28], partition_lba > 0xFFFFFFFFULL
        ? 0xFFFFFFFFU
        : (u32)partition_lba);

    if (geometry->total_sectors <= 0xFFFFU)
        fat_format_put16(&boot[19], (u16)geometry->total_sectors);
    else
        fat_format_put32(&boot[32], geometry->total_sectors);

    u32 serial = 0x414E474FU ^
        (disk << 24) ^
        (partition << 16) ^
        geometry->total_sectors;

    if (geometry->fat_bits == FAT_NATIVE_FAT32) {
        fat_format_put32(&boot[36], geometry->fat_sectors);
        fat_format_put32(&boot[44], 2U);
        fat_format_put16(&boot[48], 1U);
        fat_format_put16(&boot[50], 6U);
        boot[64] = 0x80;
        boot[66] = 0x29;
        fat_format_put32(&boot[67], serial);
        memcpy(&boot[71], label, 11);
        memcpy(&boot[82], "FAT32   ", 8);
    } else {
        fat_format_put16(&boot[22], (u16)geometry->fat_sectors);
        fat_format_put16(&boot[24], 63U);
        fat_format_put16(&boot[26], 255U);
        boot[36] = 0x80;
        boot[38] = 0x29;
        fat_format_put32(&boot[39], serial);
        memcpy(&boot[43], label, 11);

        if (geometry->fat_bits == FAT_NATIVE_FAT8)
            memcpy(&boot[54], "FAT8    ", 8);
        else if (geometry->fat_bits == FAT_NATIVE_FAT12)
            memcpy(&boot[54], "FAT12   ", 8);
        else
            memcpy(&boot[54], "FAT16   ", 8);
    }

    boot[510] = 0x55;
    boot[511] = 0xAA;
}

static void fat_format_initialize_fat_sector(
    u8 sector[SECTOR_SIZE],
    u8 bits
) {
    memset(sector, 0, SECTOR_SIZE);

    if (bits == FAT_NATIVE_FAT8) {
        sector[0] = 0xF8;
        sector[1] = 0xFF;
    } else if (bits == FAT_NATIVE_FAT12) {
        sector[0] = 0xF8;
        sector[1] = 0xFF;
        sector[2] = 0xFF;
    } else if (bits == FAT_NATIVE_FAT16) {
        sector[0] = 0xF8;
        sector[1] = 0xFF;
        sector[2] = 0xFF;
        sector[3] = 0xFF;
    } else {
        sector[0] = 0xF8;
        sector[1] = 0xFF;
        sector[2] = 0xFF;
        sector[3] = 0x0F;
        sector[4] = 0xFF;
        sector[5] = 0xFF;
        sector[6] = 0xFF;
        sector[7] = 0x0F;
        sector[8] = 0xFF;
        sector[9] = 0xFF;
        sector[10] = 0xFF;
        sector[11] = 0x0F;
    }
}

static bool fat_format_write_fats(
    unsigned int disk,
    const partinfo *part,
    const fat_format_geometry *geometry
) {
    u8 sector[SECTOR_SIZE];
    u64 first_fat = part->loc + geometry->reserved_sectors;

    for (u8 copy = 0; copy < geometry->fat_count; ++copy) {
        u64 base = first_fat + (u64)copy * geometry->fat_sectors;

        for (u32 index = 0; index < geometry->fat_sectors; ++index) {
            memset(sector, 0, sizeof(sector));
            if (index == 0)
                fat_format_initialize_fat_sector(
                    sector,
                    geometry->fat_bits
                );

            if (!disk_write_sector(base + index, sector, disk))
                return false;
        }
    }

    return true;
}

static bool fat_format_write_root(
    unsigned int disk,
    const partinfo *part,
    const fat_format_geometry *geometry,
    const u8 label[11]
) {
    u8 sector[SECTOR_SIZE];
    u64 root_lba;

    if (geometry->fat_bits == FAT_NATIVE_FAT32) {
        root_lba = part->loc + geometry->data_start;
    } else {
        root_lba = part->loc +
            geometry->reserved_sectors +
            (u64)geometry->fat_count * geometry->fat_sectors;
    }

    u32 sectors = geometry->fat_bits == FAT_NATIVE_FAT32
        ? geometry->sectors_per_cluster
        : geometry->root_sectors;

    for (u32 index = 0; index < sectors; ++index) {
        memset(sector, 0, sizeof(sector));

        if (index == 0) {
            memcpy(sector, label, 11);
            sector[11] = 0x08;
        }

        if (!disk_write_sector(root_lba + index, sector, disk))
            return false;
    }

    return true;
}

static bool fat_format_write_fsinfo(
    unsigned int disk,
    const partinfo *part,
    const fat_format_geometry *geometry
) {
    if (geometry->fat_bits != FAT_NATIVE_FAT32)
        return true;

    u8 sector[SECTOR_SIZE];
    memset(sector, 0, sizeof(sector));

    fat_format_put32(&sector[0], 0x41615252U);
    fat_format_put32(&sector[484], 0x61417272U);
    fat_format_put32(&sector[488], geometry->cluster_count - 1U);
    fat_format_put32(&sector[492], 3U);
    fat_format_put32(&sector[508], 0xAA550000U);

    if (!disk_write_sector(part->loc + 1U, sector, disk))
        return false;

    return disk_write_sector(part->loc + 7U, sector, disk);
}

static bool fat_format_partition_is_busy(
    unsigned int disk,
    unsigned int partition
) {
    if (!volumes)
        return false;

    for (unsigned int volume = 0; volume < FAT_FORMAT_VOLUME_COUNT; ++volume) {
        if (volumes[volume].disk == disk &&
            volumes[volume].partition == partition &&
            fs_volume_busy(volume))
            return true;
    }

    return false;
}

static void fat_format_detach_partition(
    unsigned int disk,
    unsigned int partition
) {
    if (!volumes)
        return;

    for (unsigned int volume = 0; volume < FAT_FORMAT_VOLUME_COUNT; ++volume) {
        if (volumes[volume].disk != disk ||
            volumes[volume].partition != partition)
            continue;

        fs_volume_invalidate(volume);
        volumes[volume].disk = FAT_FORMAT_DISK_COUNT;
        volumes[volume].partition = 0;
    }
}

int fat_format_partition(
    unsigned int disk,
    unsigned int partition,
    const fat_format_options *options
) {
    if (!options || !disktable ||
        disk >= FAT_FORMAT_DISK_COUNT ||
        partition >= FAT_FORMAT_PARTITION_COUNT)
        return FAT_FORMAT_INVALID;

    if (options->confirmation != FAT_FORMAT_CONFIRMATION)
        return FAT_FORMAT_CONFIRMATION_REQUIRED;

    partinfo *part = &disktable[disk].parts[partition];
    if (part->loc == 0 || part->size == 0 ||
        part->loc > 0xFFFFFFFFULL ||
        part->loc > 0xFFFFFFFFFFFFFFFFULL - part->size)
        return FAT_FORMAT_INVALID;

    u64 partition_end = part->loc + part->size;
    if (disktable[disk].blocks == 0 ||
        partition_end > disktable[disk].blocks)
        return FAT_FORMAT_INVALID;

    fat_format_geometry geometry;
    if (!fat_format_geometry_build(part->size, options, &geometry))
        return FAT_FORMAT_UNSUPPORTED_SIZE;

    u8 label[11];
    if (!fat_format_make_label(options->label, label))
        return FAT_FORMAT_INVALID;

    if (fat_format_partition_is_busy(disk, partition))
        return FAT_FORMAT_BUSY;

    if (disk_flush_all() != 0)
        return FAT_FORMAT_IO_ERROR;

    fat_format_detach_partition(disk, partition);
    part->fs = none;
    part->fsdata = 0;

    if (!fat_format_write_fats(disk, part, &geometry))
        return FAT_FORMAT_IO_ERROR;

    if (!fat_format_write_root(disk, part, &geometry, label))
        return FAT_FORMAT_IO_ERROR;

    if (!fat_format_write_fsinfo(disk, part, &geometry))
        return FAT_FORMAT_IO_ERROR;

    u8 boot[SECTOR_SIZE];
    fat_format_build_boot(boot, disk, partition, part->loc, &geometry, label);

    if (geometry.fat_bits == FAT_NATIVE_FAT32 &&
        !disk_write_sector(part->loc + 6U, boot, disk))
        return FAT_FORMAT_IO_ERROR;

    if (!disk_write_sector(part->loc, boot, disk))
        return FAT_FORMAT_IO_ERROR;

    fat_native_volume mounted;
    if (!fat_native_mount(&mounted, disk, partition) ||
        mounted.fat_bits != geometry.fat_bits)
        return FAT_FORMAT_VERIFY_FAILED;

    if (disk_flush_all() != 0)
        return FAT_FORMAT_IO_ERROR;

    if (geometry.fat_bits == FAT_NATIVE_FAT8)
        part->fs = fat8;
    else if (geometry.fat_bits == FAT_NATIVE_FAT12)
        part->fs = fat12;
    else if (geometry.fat_bits == FAT_NATIVE_FAT16)
        part->fs = fat16;
    else
        part->fs = fat32;

    part->fsdata = 0;
    return FAT_FORMAT_OK;
}
