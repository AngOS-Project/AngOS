#ifndef ANGOS_VOLUME_H
#define ANGOS_VOLUME_H

#include <types.h>
#include <disk.h>

typedef struct {
    char letter;
    unsigned int disk;
    unsigned int partition;
    FS filesystem;
    u64 start_lba;
    u64 total_sectors;
    u64 total_bytes;
    u32 cluster_count;
    u16 bytes_per_sector;
    u8 sectors_per_cluster;
} volume_info;

void volume_manager_scan(void);
bool volume_get_info(unsigned int volume, volume_info *info);
bool volume_mount_partition(unsigned int disk, unsigned int partition, unsigned int *volume_out);
bool volume_unmount(unsigned int volume);
unsigned int volume_count(void);

#endif
