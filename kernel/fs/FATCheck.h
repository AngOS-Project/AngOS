#ifndef ANGOS_FAT_CHECK_H
#define ANGOS_FAT_CHECK_H

#include <types.h>

#define FAT_CHECK_CLEAN 0
#define FAT_CHECK_ISSUES 1
#define FAT_CHECK_INVALID -1
#define FAT_CHECK_IO_ERROR -2
#define FAT_CHECK_NO_MEMORY -3
#define FAT_CHECK_TOO_LARGE -4
#define FAT_CHECK_BUSY -5
#define FAT_CHECK_UNSAFE -6

#define FAT_REPAIR_CONFIRMATION 0x52505231U

typedef struct {
    u32 total_clusters;
    u32 free_clusters;
    u32 allocated_clusters;
    u32 referenced_clusters;
    u32 lost_clusters;
    u32 bad_clusters;
    u32 reserved_clusters;
    u32 files_checked;
    u32 directories_checked;
    u32 invalid_chains;
    u32 cross_linked_clusters;
    u32 fat_mirror_mismatches;
    u32 invalid_entries;
    u32 repaired_clusters;
    u32 errors;
} fat_check_report;

int fat_check_volume(unsigned int volume, fat_check_report *report);
int fat_repair_lost_clusters(unsigned int volume, u32 confirmation, fat_check_report *report);

#endif
