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
static block_error last_error;

static u64 block_irq_save(void) {
#ifdef ANGOS_BLOCK_TEST
    return 0;
#else
    u64 flags;
    __asm__ volatile("pushfq; popq %0; cli" : "=r"(flags) :: "memory");
    return flags;
#endif
}

static void block_irq_restore(u64 flags) {
#ifdef ANGOS_BLOCK_TEST
    (void)flags;
#else
    if (flags & (1ULL << 9))
        __asm__ volatile("sti" ::: "memory");
#endif
}

bool block_init(void) {
    u64 flags = block_irq_save();
    if (!block_ready) {
        memset(devices, 0, sizeof(devices));
        last_error = BLOCK_ERROR_NONE;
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

static block_error block_validate(u32 id, u64 lba, u32 count,
                                   const void *buffer) {
    if (!block_ready || id >= BLOCK_DEVICE_MAX || !devices[id].used)
        return BLOCK_ERROR_INVALID_DEVICE;
    if (!buffer || !count || count > BLOCK_MAX_TRANSFER)
        return BLOCK_ERROR_INVALID_ARGUMENT;
    u64 capacity = devices[id].operations.sector_count;
    if (lba >= capacity || (u64)count > capacity - lba)
        return BLOCK_ERROR_OUT_OF_RANGE;
    return BLOCK_ERROR_NONE;
}

bool block_read(u32 id, u64 lba, u32 count, void *buffer) {
    u64 flags = block_irq_save();
    last_error = block_validate(id, lba, count, buffer);
    if (last_error != BLOCK_ERROR_NONE) {
        block_irq_restore(flags);
        return false;
    }
    if (!devices[id].operations.read(devices[id].context, lba, count, buffer)) {
        last_error = BLOCK_ERROR_IO;
        block_irq_restore(flags);
        return false;
    }
    last_error = BLOCK_ERROR_NONE;
    block_irq_restore(flags);
    return true;
}

bool block_write(u32 id, u64 lba, u32 count, const void *buffer) {
    u64 flags = block_irq_save();
    last_error = block_validate(id, lba, count, buffer);
    if (last_error != BLOCK_ERROR_NONE) {
        block_irq_restore(flags);
        return false;
    }
    if (!devices[id].operations.write) {
        last_error = BLOCK_ERROR_READ_ONLY;
        block_irq_restore(flags);
        return false;
    }
    if (!devices[id].operations.write(devices[id].context, lba, count, buffer)) {
        last_error = BLOCK_ERROR_IO;
        block_irq_restore(flags);
        return false;
    }
    last_error = BLOCK_ERROR_NONE;
    block_irq_restore(flags);
    return true;
}

bool block_flush(u32 id) {
    u64 flags = block_irq_save();
    if (!block_ready || id >= BLOCK_DEVICE_MAX || !devices[id].used) {
        last_error = BLOCK_ERROR_INVALID_DEVICE;
        block_irq_restore(flags);
        return false;
    }
    if (devices[id].operations.flush &&
        !devices[id].operations.flush(devices[id].context)) {
        last_error = BLOCK_ERROR_IO;
        block_irq_restore(flags);
        return false;
    }
    last_error = BLOCK_ERROR_NONE;
    block_irq_restore(flags);
    return true;
}

block_error block_last_error(void) {
    u64 flags = block_irq_save();
    block_error result = last_error;
    block_irq_restore(flags);
    return result;
}
