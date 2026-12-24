#include <types.h>
#include <string.h>
#include <block.h>

typedef struct {
    bool used;
    block_device_operations operations;
    void *context;
} block_device;

static block_device devices[BLOCK_DEVICE_MAX];
static bool block_ready;

bool block_init(void) {
    if (block_ready)
        return true;
    memset(devices, 0, sizeof(devices));
    block_ready = true;
    return true;
}

bool block_register(const block_device_operations *operations, void *context, u32 *id) {
    if (!block_ready || !operations || !id || !operations->sector_count ||
        operations->sector_size == 0 || !operations->read || !operations->write ||
        !operations->flush)
        return false;

    for (u32 i = 0; i < BLOCK_DEVICE_MAX; ++i) {
        if (devices[i].used)
            continue;
        devices[i].operations = *operations;
        devices[i].context = context;
        devices[i].used = true;
        *id = i;
        return true;
    }
    return false;
}

bool block_unregister(u32 id) {
    if (!block_ready || id >= BLOCK_DEVICE_MAX || !devices[id].used)
        return false;
    if (!devices[id].operations.flush(devices[id].context))
        return false;
    memset(&devices[id], 0, sizeof(devices[id]));
    return true;
}

bool block_get_info(u32 id, block_device_info *info) {
    if (!block_ready || id >= BLOCK_DEVICE_MAX || !info || !devices[id].used)
        return false;
    info->id = id;
    info->sector_count = devices[id].operations.sector_count;
    info->sector_size = devices[id].operations.sector_size;
    info->present = true;
    return true;
}

static bool block_request_valid(u32 id, u64 lba, u32 count, const void *buffer) {
    if (!block_ready || id >= BLOCK_DEVICE_MAX || !devices[id].used ||
        !buffer || !count || count > BLOCK_MAX_TRANSFER)
        return false;
    u64 capacity = devices[id].operations.sector_count;
    return lba < capacity && (u64)count <= capacity - lba;
}

bool block_read(u32 id, u64 lba, u32 count, void *buffer) {
    return block_request_valid(id, lba, count, buffer) &&
        devices[id].operations.read(devices[id].context, lba, count, buffer);
}

bool block_write(u32 id, u64 lba, u32 count, const void *buffer) {
    return block_request_valid(id, lba, count, buffer) &&
        devices[id].operations.write(devices[id].context, lba, count, buffer);
}

bool block_flush(u32 id) {
    if (!block_ready || id >= BLOCK_DEVICE_MAX || !devices[id].used)
        return false;
    return devices[id].operations.flush(devices[id].context);
}
