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

static u64 block_irq_save(void) {
    u64 flags;
    __asm__ volatile("pushfq; popq %0; cli" : "=r"(flags) :: "memory");
    return flags;
}

static void block_irq_restore(u64 flags) {
    if (flags & (1ULL << 9))
        __asm__ volatile("sti" ::: "memory");
}

bool block_init(void) {
    u64 flags = block_irq_save();
    if (!block_ready) {
        memset(devices, 0, sizeof(devices));
        block_ready = true;
    }
    block_irq_restore(flags);
    return true;
}

bool block_register(const block_device_operations *operations, void *context, u32 *id) {
    if (!operations || !id || !operations->sector_count ||
        operations->sector_size == 0 || !operations->read)
        return false;

    u64 flags = block_irq_save();
    if (!block_ready) {
        block_irq_restore(flags);
        return false;
    }

    for (u32 i = 0; i < BLOCK_DEVICE_MAX; ++i) {
        if (devices[i].used)
            continue;
        devices[i].operations = *operations;
        devices[i].context = context;
        devices[i].used = true;
        *id = i;
        block_irq_restore(flags);
        return true;
    }

    block_irq_restore(flags);
    return false;
}

bool block_get_info(u32 id, block_device_info *info) {
    if (!info || id >= BLOCK_DEVICE_MAX)
        return false;

    u64 flags = block_irq_save();
    if (!block_ready || !devices[id].used) {
        block_irq_restore(flags);
        return false;
    }

    info->id = id;
    info->sector_count = devices[id].operations.sector_count;
    info->sector_size = devices[id].operations.sector_size;
    info->present = true;
    block_irq_restore(flags);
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
    u64 flags = block_irq_save();
    bool result = block_request_valid(id, lba, count, buffer) &&
        devices[id].operations.read(devices[id].context, lba, count, buffer);
    block_irq_restore(flags);
    return result;
}

bool block_write(u32 id, u64 lba, u32 count, const void *buffer) {
    u64 flags = block_irq_save();
    bool result = block_request_valid(id, lba, count, buffer) &&
        devices[id].operations.write &&
        devices[id].operations.write(devices[id].context, lba, count, buffer);
    block_irq_restore(flags);
    return result;
}

bool block_flush(u32 id) {
    u64 flags = block_irq_save();
    bool result = block_ready && id < BLOCK_DEVICE_MAX &&
        devices[id].used &&
        (!devices[id].operations.flush ||
         devices[id].operations.flush(devices[id].context));
    block_irq_restore(flags);
    return result;
}
