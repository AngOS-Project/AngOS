#ifndef ANGOS_FAT_FORMAT_H
#define ANGOS_FAT_FORMAT_H

#include <types.h>

#define FAT_FORMAT_CONFIRMATION 0x46415446U

#define FAT_FORMAT_OK 0
#define FAT_FORMAT_INVALID -1
#define FAT_FORMAT_CONFIRMATION_REQUIRED -2
#define FAT_FORMAT_BUSY -3
#define FAT_FORMAT_IO_ERROR -4
#define FAT_FORMAT_UNSUPPORTED_SIZE -5
#define FAT_FORMAT_VERIFY_FAILED -6

typedef struct {
    u8 fat_bits;
    u8 sectors_per_cluster;
    char label[12];
    u32 confirmation;
} fat_format_options;

int fat_format_partition(
    unsigned int disk,
    unsigned int partition,
    const fat_format_options *options
);

#endif
