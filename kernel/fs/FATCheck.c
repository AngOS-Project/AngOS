#include <types.h>
#include <string.h>
#include <stdlib.h>
#include <disk.h>
#include <FS.h>
#include "FATCheck.h"
#include "FATNode.h"

#define FAT_CHECK_BITMAP_LIMIT (16U * 1024U * 1024U)
#define FAT_CHECK_MAX_DEPTH 64U

typedef struct {
    fat_node node;
    u32 depth;
} fat_check_directory;

typedef struct {
    fat_node_fs filesystem;
    fat_check_report *report;
    u8 *claimed;
    u32 bitmap_size;
} fat_check_state;

static u32 fat_check_eoc_floor(u8 bits) {
    if (bits == FAT_NATIVE_FAT8)
        return 0xF8U;
    if (bits == FAT_NATIVE_FAT12)
        return 0xFF8U;
    if (bits == FAT_NATIVE_FAT16)
        return 0xFFF8U;
    return 0x0FFFFFF8U;
}

static u32 fat_check_reserved_floor(u8 bits) {
    if (bits == FAT_NATIVE_FAT8)
        return 0xF0U;
    if (bits == FAT_NATIVE_FAT12)
        return 0xFF0U;
    if (bits == FAT_NATIVE_FAT16)
        return 0xFFF0U;
    return 0x0FFFFFF0U;
}

static u32 fat_check_bad_value(u8 bits) {
    if (bits == FAT_NATIVE_FAT8)
        return 0xF7U;
    if (bits == FAT_NATIVE_FAT12)
        return 0xFF7U;
    if (bits == FAT_NATIVE_FAT16)
        return 0xFFF7U;
    return 0x0FFFFFF7U;
}

static bool fat_check_bit_get(const u8 *bitmap, u32 cluster) {
    return (bitmap[cluster >> 3] & (u8)(1U << (cluster & 7U))) != 0;
}

static void fat_check_bit_set(u8 *bitmap, u32 cluster) {
    bitmap[cluster >> 3] |= (u8)(1U << (cluster & 7U));
}

static void fat_check_chain_error(fat_check_report *report) {
    ++report->invalid_chains;
    ++report->errors;
}

static bool fat_check_format_matches(FS format, u8 bits) {
    if (format == fat8)
        return bits == FAT_NATIVE_FAT8;
    if (format == fat12)
        return bits == FAT_NATIVE_FAT12;
    if (format == fat16)
        return bits == FAT_NATIVE_FAT16;
    if (format == fat32)
        return bits == FAT_NATIVE_FAT32;
    return false;
}

static bool fat_check_volume_is_busy(unsigned int disk, unsigned int partition) {
    if (!volumes)
        return false;

    for (unsigned int volume = 0; volume < LETTERS; ++volume) {
        if (volumes[volume].disk == disk &&
            volumes[volume].partition == partition &&
            fs_volume_busy(volume))
            return true;
    }

    return false;
}

static int fat_check_mark_chain(
    fat_check_state *state,
    u32 first_cluster,
    u64 required_clusters,
    bool fixed_root,
    bool *duplicate
) {
    const fat_native_volume *volume = &state->filesystem.volume;
    fat_check_report *report = state->report;
    *duplicate = false;

    if (fixed_root)
        return FAT_CHECK_CLEAN;

    if (required_clusters == 0 && first_cluster == 0)
        return FAT_CHECK_CLEAN;

    if (first_cluster < 2 ||
        first_cluster > volume->cluster_count + 1U ||
        required_clusters > volume->cluster_count) {
        fat_check_chain_error(report);
        return FAT_CHECK_ISSUES;
    }

    u32 current = first_cluster;
    u64 length = 0;

    for (u32 step = 0; step < volume->cluster_count; ++step) {
        if (current < 2 || current > volume->cluster_count + 1U) {
            fat_check_chain_error(report);
            return FAT_CHECK_ISSUES;
        }

        if (fat_check_bit_get(state->claimed, current)) {
            if (!*duplicate) {
                ++report->cross_linked_clusters;
                ++report->errors;
            }
            *duplicate = true;
        } else {
            fat_check_bit_set(state->claimed, current);
            ++report->referenced_clusters;
        }

        ++length;

        u32 next = 0;
        int next_state = fat_native_chain_next(volume, current, &next);

        if (next_state == FAT_NATIVE_CHAIN_END) {
            if (length < required_clusters) {
                fat_check_chain_error(report);
                return FAT_CHECK_ISSUES;
            }
            return FAT_CHECK_CLEAN;
        }

        if (next_state != FAT_NATIVE_CHAIN_NEXT) {
            fat_check_chain_error(report);
            return FAT_CHECK_ISSUES;
        }

        current = next;
    }

    fat_check_chain_error(report);
    return FAT_CHECK_ISSUES;
}

static bool fat_check_queue_push(
    fat_check_directory **queue,
    u32 *count,
    u32 *capacity,
    const fat_node *node,
    u32 depth
) {
    if (*count == *capacity) {
        u32 next_capacity = *capacity ? *capacity * 2U : 32U;
        if (next_capacity < *capacity ||
            (u64)next_capacity * sizeof(fat_check_directory) > 0xFFFFFFFFULL)
            return false;

        fat_check_directory *replacement =
            malloc((size_t)next_capacity * sizeof(fat_check_directory));
        if (!replacement)
            return false;

        if (*queue) {
            memcpy(replacement, *queue, (size_t)*count * sizeof(fat_check_directory));
            free(*queue);
        }

        *queue = replacement;
        *capacity = next_capacity;
    }

    (*queue)[*count].node = *node;
    (*queue)[*count].depth = depth;
    ++*count;
    return true;
}

static bool fat_check_dot_entry(const char *name) {
    return name && name[0] == '.' &&
        (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'));
}

static int fat_check_walk_tree(fat_check_state *state, const fat_node *root) {
    fat_check_directory *queue = 0;
    u32 count = 0;
    u32 capacity = 0;
    u32 cursor = 0;

    bool duplicate = false;
    int mark_result = fat_check_mark_chain(
        state,
        root->first_cluster,
        root->fixed_root ? 0 : 1,
        root->fixed_root != 0,
        &duplicate
    );

    if (mark_result < 0)
        return mark_result;

    if (!fat_check_queue_push(&queue, &count, &capacity, root, 0)) {
        free(queue);
        return FAT_CHECK_NO_MEMORY;
    }

    while (cursor < count) {
        fat_check_directory current = queue[cursor++];
        if (current.depth > FAT_CHECK_MAX_DEPTH) {
            ++state->report->invalid_entries;
            ++state->report->errors;
            continue;
        }

        fat_node_dir iterator;
        if (!fat_node_dir_open(&state->filesystem, &current.node, &iterator)) {
            ++state->report->invalid_entries;
            ++state->report->errors;
            continue;
        }

        ++state->report->directories_checked;

        fat_node_entry entry;
        int status;

        while ((status = fat_node_dir_next(&iterator, &entry)) == FAT_NODE_ENTRY) {
            if (fat_check_dot_entry(entry.name))
                continue;

            if (entry.type == FAT_NODE_DIRECTORY) {
                bool child_duplicate = false;
                int child_result = fat_check_mark_chain(
                    state,
                    entry.node.first_cluster,
                    1,
                    false,
                    &child_duplicate
                );

                if (child_result != FAT_CHECK_CLEAN || child_duplicate)
                    continue;

                if (current.depth >= FAT_CHECK_MAX_DEPTH) {
                    ++state->report->invalid_entries;
                    ++state->report->errors;
                    continue;
                }

                if (!fat_check_queue_push(
                        &queue,
                        &count,
                        &capacity,
                        &entry.node,
                        current.depth + 1U)) {
                    free(queue);
                    return FAT_CHECK_NO_MEMORY;
                }
            } else {
                u32 cluster_bytes =
                    (u32)state->filesystem.volume.bytes_per_sector *
                    state->filesystem.volume.sectors_per_cluster;
                if (cluster_bytes == 0) {
                    free(queue);
                    return FAT_CHECK_INVALID;
                }

                u64 required =
                    ((u64)entry.node.size + cluster_bytes - 1U) /
                    cluster_bytes;
                bool file_duplicate = false;
                fat_check_mark_chain(
                    state,
                    entry.node.first_cluster,
                    required,
                    false,
                    &file_duplicate
                );
                ++state->report->files_checked;
            }
        }

        if (status == FAT_NODE_ERROR) {
            ++state->report->invalid_entries;
            ++state->report->errors;
        }
    }

    free(queue);
    return state->report->errors ? FAT_CHECK_ISSUES : FAT_CHECK_CLEAN;
}

static int fat_check_account_clusters(fat_check_state *state) {
    const fat_native_volume *volume = &state->filesystem.volume;
    fat_check_report *report = state->report;
    u32 last_cluster = volume->cluster_count + 1U;
    u32 eoc_floor = fat_check_eoc_floor(volume->fat_bits);
    u32 reserved_floor = fat_check_reserved_floor(volume->fat_bits);
    u32 bad_value = fat_check_bad_value(volume->fat_bits);

    report->total_clusters = volume->cluster_count;

    if (volume->mirrored && volume->fat_count > 1U) {
        u8 primary[SECTOR_SIZE];
        u8 alternate[SECTOR_SIZE];
        u64 first_fat = volume->partition_lba + volume->fat_start;

        for (u8 copy = 1; copy < volume->fat_count; ++copy) {
            u64 copy_start = first_fat + (u64)copy * volume->fat_sectors;

            for (u32 sector = 0; sector < volume->fat_sectors; ++sector) {
                if (!disk_read_sector(first_fat + sector, primary, volume->disk) ||
                    !disk_read_sector(copy_start + sector, alternate, volume->disk))
                    return FAT_CHECK_IO_ERROR;

                if (memcmp(primary, alternate, SECTOR_SIZE) != 0) {
                    ++report->fat_mirror_mismatches;
                    ++report->errors;
                }
            }
        }
    }

    for (u32 cluster = 2; cluster <= last_cluster; ++cluster) {
        u32 value = 0;
        if (!fat_native_fat_read(volume, cluster, &value))
            return FAT_CHECK_IO_ERROR;

        if (value == 0) {
            ++report->free_clusters;
            continue;
        }

        if (value == bad_value) {
            ++report->bad_clusters;
            continue;
        }

        if (value >= reserved_floor && value < eoc_floor) {
            ++report->reserved_clusters;
            ++report->invalid_entries;
            ++report->errors;
            continue;
        }

        if (value >= eoc_floor ||
            (value >= 2 && value <= last_cluster)) {
            ++report->allocated_clusters;
            if (!fat_check_bit_get(state->claimed, cluster)) {
                ++report->lost_clusters;
                ++report->errors;
            }
            continue;
        }

        ++report->invalid_entries;
        ++report->errors;
    }

    return report->errors ? FAT_CHECK_ISSUES : FAT_CHECK_CLEAN;
}

static int fat_check_run(
    unsigned int volume_index,
    fat_check_report *report,
    fat_node_fs *filesystem_out,
    u8 **bitmap_out,
    u32 *bitmap_size_out
) {
    if (!report || volume_index >= LETTERS || !volumes || !disktable)
        return FAT_CHECK_INVALID;

    memset(report, 0, sizeof(*report));

    unsigned int disk = volumes[volume_index].disk;
    unsigned int partition = volumes[volume_index].partition;

    if (disk >= 4 || partition >= 4)
        return FAT_CHECK_INVALID;

    if (fat_check_volume_is_busy(disk, partition))
        return FAT_CHECK_BUSY;

    partinfo *part = &disktable[disk].parts[partition];
    if (part->fs != fat8 && part->fs != fat12 &&
        part->fs != fat16 && part->fs != fat32)
        return FAT_CHECK_INVALID;

    fat_node_fs filesystem;
    if (!fat_node_mount(&filesystem, disk, partition))
        return FAT_CHECK_IO_ERROR;

    if (!fat_check_format_matches(part->fs, filesystem.volume.fat_bits))
        return FAT_CHECK_INVALID;

    u32 last_cluster = filesystem.volume.cluster_count + 1U;
    u32 bitmap_size = (last_cluster + 8U) / 8U;

    if (bitmap_size == 0 || bitmap_size > FAT_CHECK_BITMAP_LIMIT)
        return FAT_CHECK_TOO_LARGE;

    u8 *bitmap = malloc(bitmap_size);
    if (!bitmap)
        return FAT_CHECK_NO_MEMORY;

    memset(bitmap, 0, bitmap_size);

    fat_check_state state;
    state.filesystem = filesystem;
    state.report = report;
    state.claimed = bitmap;
    state.bitmap_size = bitmap_size;

    fat_node root;
    if (!fat_node_root(&filesystem, &root)) {
        free(bitmap);
        return FAT_CHECK_INVALID;
    }

    int tree_result = fat_check_walk_tree(&state, &root);
    if (tree_result < 0) {
        free(bitmap);
        return tree_result;
    }

    int account_result = fat_check_account_clusters(&state);
    if (account_result < 0) {
        free(bitmap);
        return account_result;
    }

    if (filesystem_out)
        *filesystem_out = filesystem;

    if (bitmap_out)
        *bitmap_out = bitmap;
    else
        free(bitmap);

    if (bitmap_size_out)
        *bitmap_size_out = bitmap_size;

    return report->errors ? FAT_CHECK_ISSUES : FAT_CHECK_CLEAN;
}

int fat_check_volume(unsigned int volume, fat_check_report *report) {
    return fat_check_run(volume, report, 0, 0, 0);
}

static bool fat_check_update_fsinfo(
    const fat_native_volume *volume,
    u32 free_clusters,
    u32 next_free
) {
    if (volume->fat_bits != FAT_NATIVE_FAT32 ||
        volume->fsinfo_sector == 0xFFFFFFFFU)
        return true;

    u8 sector[SECTOR_SIZE];
    u64 lba = volume->partition_lba + volume->fsinfo_sector;

    if (!disk_read_sector(lba, sector, volume->disk))
        return false;

    sector[0] = 0x52;
    sector[1] = 0x52;
    sector[2] = 0x61;
    sector[3] = 0x41;
    sector[484] = 0x72;
    sector[485] = 0x72;
    sector[486] = 0x41;
    sector[487] = 0x61;

    sector[488] = (u8)free_clusters;
    sector[489] = (u8)(free_clusters >> 8);
    sector[490] = (u8)(free_clusters >> 16);
    sector[491] = (u8)(free_clusters >> 24);
    sector[492] = (u8)next_free;
    sector[493] = (u8)(next_free >> 8);
    sector[494] = (u8)(next_free >> 16);
    sector[495] = (u8)(next_free >> 24);

    sector[508] = 0;
    sector[509] = 0;
    sector[510] = 0x55;
    sector[511] = 0xAA;

    if (!disk_write_sector(lba, sector, volume->disk))
        return false;

    u8 boot[SECTOR_SIZE];
    if (!disk_read_sector(volume->partition_lba, boot, volume->disk))
        return false;

    u16 backup_boot =
        (u16)boot[50] | ((u16)boot[51] << 8);
    u64 backup_fsinfo = (u64)backup_boot + volume->fsinfo_sector;

    if (backup_boot != 0 &&
        backup_boot < volume->fat_start &&
        backup_fsinfo < volume->fat_start &&
        backup_fsinfo != volume->fsinfo_sector) {
        if (!disk_write_sector(
                volume->partition_lba + backup_fsinfo,
                sector,
                volume->disk))
            return false;
    }

    return true;
}

int fat_repair_lost_clusters(
    unsigned int volume_index,
    u32 confirmation,
    fat_check_report *report
) {
    if (confirmation != FAT_REPAIR_CONFIRMATION)
        return FAT_CHECK_INVALID;
    if (!report)
        return FAT_CHECK_INVALID;

    fat_node_fs filesystem;
    u8 *bitmap = 0;
    u32 bitmap_size = 0;

    int result = fat_check_run(
        volume_index,
        report,
        &filesystem,
        &bitmap,
        &bitmap_size
    );

    if (result < 0) {
        free(bitmap);
        return result;
    }

    if (report->invalid_chains != 0 ||
        report->cross_linked_clusters != 0 ||
        report->fat_mirror_mismatches != 0 ||
        report->invalid_entries != 0) {
        free(bitmap);
        return FAT_CHECK_UNSAFE;
    }

    if (report->lost_clusters == 0) {
        free(bitmap);
        return FAT_CHECK_CLEAN;
    }

    u32 reclaimed = 0;
    u32 last_cluster = filesystem.volume.cluster_count + 1U;
    u32 eoc_floor = fat_check_eoc_floor(filesystem.volume.fat_bits);
    u32 reserved_floor = fat_check_reserved_floor(filesystem.volume.fat_bits);
    u32 bad_value = fat_check_bad_value(filesystem.volume.fat_bits);

    for (u32 cluster = 2; cluster <= last_cluster; ++cluster) {
        if (fat_check_bit_get(bitmap, cluster))
            continue;

        u32 value = 0;
        if (!fat_native_fat_read(&filesystem.volume, cluster, &value)) {
            free(bitmap);
            return FAT_CHECK_IO_ERROR;
        }

        bool allocated = value >= eoc_floor ||
            (value >= 2 && value <= last_cluster);

        if (!allocated || value == bad_value ||
            (value >= reserved_floor && value < eoc_floor))
            continue;

        if (!fat_native_fat_write(&filesystem.volume, cluster, 0)) {
            free(bitmap);
            return FAT_CHECK_IO_ERROR;
        }

        ++reclaimed;
    }

    u32 next_free = 0xFFFFFFFFU;
    for (u32 cluster = 2; cluster <= last_cluster; ++cluster) {
        u32 value = 0;
        if (!fat_native_fat_read(&filesystem.volume, cluster, &value)) {
            free(bitmap);
            return FAT_CHECK_IO_ERROR;
        }
        if (value == 0) {
            next_free = cluster;
            break;
        }
    }

    if (!fat_check_update_fsinfo(
            &filesystem.volume,
            report->free_clusters + reclaimed,
            next_free)) {
        free(bitmap);
        return FAT_CHECK_IO_ERROR;
    }

    if (disk_flush_all() != 0) {
        free(bitmap);
        return FAT_CHECK_IO_ERROR;
    }

    unsigned int disk = volumes[volume_index].disk;
    unsigned int partition = volumes[volume_index].partition;
    for (unsigned int volume = 0; volume < LETTERS; ++volume) {
        if (volumes[volume].disk == disk &&
            volumes[volume].partition == partition)
            fs_volume_invalidate(volume);
    }

    report->repaired_clusters = reclaimed;
    report->lost_clusters = 0;
    report->free_clusters += reclaimed;
    if (report->allocated_clusters >= reclaimed)
        report->allocated_clusters -= reclaimed;
    report->errors = 0;

    free(bitmap);
    return FAT_CHECK_CLEAN;
}
