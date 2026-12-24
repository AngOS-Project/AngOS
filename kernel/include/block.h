#ifndef ANGOS_BLOCK_H
#define ANGOS_BLOCK_H

#include <types.h>

#define BLOCK_DEVICE_MAX 16U
#define BLOCK_SECTOR_SIZE 512U
#define BLOCK_MAX_TRANSFER 128U

typedef struct {
    u64 sector_count;
    u32 sector_size;
    bool (*read)(void *context, u64 lba, u32 count, void *buffer);
    bool (*write)(void *context, u64 lba, u32 count, const void *buffer);
    bool (*flush)(void *context);
} block_device_operations;

typedef enum {
    BLOCK_ERROR_NONE = 0,
    BLOCK_ERROR_INVALID_DEVICE,
    BLOCK_ERROR_INVALID_ARGUMENT,
    BLOCK_ERROR_OUT_OF_RANGE,
    BLOCK_ERROR_READ_ONLY,
    BLOCK_ERROR_IO
} block_error;

typedef struct {
    u32 id;
    u64 sector_count;
    u32 sector_size;
    bool present;
} block_device_info;

bool block_init(void);
bool block_register(const block_device_operations *operations, void *context, u32 *id);
bool block_get_info(u32 id, block_device_info *info);
bool block_read(u32 id, u64 lba, u32 count, void *buffer);
bool block_write(u32 id, u64 lba, u32 count, const void *buffer);
bool block_flush(u32 id);
block_error block_last_error(void);

#endif
