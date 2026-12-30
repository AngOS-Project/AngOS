#include <types.h>

#include <diagnostics.h>
#include <string.h>
#include <stdlib.h>
#ifdef ANGOS_ATA_TEST
#include <ata_test_io.h>
#else
#include <arch/x86/io.h>
#endif
#include <syscall.h>
#include <FS.h>
#include <Volume.h>
#include <block.h>

#define PRIMARY 0x1F0
#define SECOND  0x170

#define DAT     0
#define ERR     1
#define FEA     1
#define SEC     2
#define LBALO   3
#define LBAMID  4
#define LBAHI   5
#define DHR     6
#define STS     7
#define CMD     7

#define ERROR    0x01
#define IDX      0x02
#define CORR     0x04
#define DRQ      0x08
#define SRV      0x10
#define DF       0x20
#define RDY      0x40
#define BSY      0x80

#define READ      0x24
#define WRITE     0x34
#define IDENTIFY  0xEC

#define DISKS 4
#define DISK_FLUSH_CACHE 0x01U
#define DISK_FLUSH_CACHE_EXT 0x02U
#define DISK_WRITE_CACHE_ENABLED 0x04U

static u64 disk_capacity[DISKS];
static u8 disk_flush_flags[DISKS];
static u32 disk_block_ids[DISKS];
static bool disk_block_registered[DISKS];
static unsigned int disk_block_contexts[DISKS];

diskdata *disktable;
volume_t *volumes;

void smalldelay(void) {
    for (u8 i = 0; i < 15; ++i)
        inb(PRIMARY + STS);
}

static bool ata_wait_not_busy(u16 port) {
    for (u32 i = 0; i < 1000000; ++i) {
        u8 status = inb(port + STS);
        if (status == 0)
            return false;
        if (!(status & BSY))
            return !(status & (ERROR | DF));
    }
    return false;
}

static bool ata_select_drive(u16 port, u8 select) {
    u8 status = 0;
    bool idle = false;

    for (u32 i = 0; i < 1000000; ++i) {
        status = inb(port + STS);
        if (status == 0 || status == 0xFF || !(status & (BSY | DRQ))) {
            idle = true;
            break;
        }
    }

    if (!idle)
        return false;

    outb(port + DHR, select);
    for (u8 i = 0; i < 15; ++i)
        inb(port + STS);

    for (u32 i = 0; i < 1000000; ++i) {
        status = inb(port + STS);
        if (status == 0 || status == 0xFF)
            return false;
        if (status & BSY)
            continue;
        if (status & (ERROR | DF))
            return false;
        if (!(status & DRQ))
            return true;
    }

    return false;
}

static bool ata_wait_drq(u16 port) {
    for (u32 i = 0; i < 1000000; ++i) {
        u8 status = inb(port + STS);
        if (status == 0 || (status & (ERROR | DF)))
            return false;
        if (!(status & BSY) && (status & DRQ))
            return true;
    }
    return false;
}

static bool ata_request_valid(u64 LBA, u32 count, unsigned int disk) {
    const u64 max_lba = 0x0000FFFFFFFFFFFFULL;
    if (disk >= DISKS || count == 0 || count > 128 || LBA > max_lba || (u64)(count - 1) > max_lba - LBA) {
        diagnostics_log("Disk: invalid drive, sector range or transfer count.");
        return false;
    }
    u64 capacity = disk_capacity[disk];
    if (!capacity && disktable)
        capacity = disktable[disk].blocks;
    if (capacity && (LBA >= capacity || (u64)count > capacity - LBA)) {
        diagnostics_log("Disk: request exceeds the reported drive capacity.");
        return false;
    }
    return true;
}

static bool disk_read_failed(void *buffer, const char *message) {
    memset(buffer, 0, SECTOR_SIZE);
    diagnostics_log(message);
    return false;
}

bool disk_probe(unsigned int disk, u64 *blocks) {
    if (!blocks || disk >= DISKS)
        return false;

    *blocks = 0;
    disk_capacity[disk] = 0;
    disk_flush_flags[disk] = 0;

    u16 port = disk >= 2 ? SECOND : PRIMARY;
    u16 id[256];

    outb(port + DHR, disk % 2 ? 0xB0 : 0xA0);

    for (u8 i = 0; i < 15; ++i)
        inb(port + STS);

    u8 status = inb(port + STS);
    if (status == 0 || status == 0xFF)
        return false;

    outb(port + SEC, 0);
    outb(port + LBALO, 0);
    outb(port + LBAMID, 0);
    outb(port + LBAHI, 0);
    outb(port + CMD, IDENTIFY);

    status = inb(port + STS);
    if (status == 0 || status == 0xFF)
        return false;

    if (!ata_wait_not_busy(port))
        return false;

    if (inb(port + LBAMID) != 0 || inb(port + LBAHI) != 0)
        return false;

    if (!ata_wait_drq(port))
        return false;

    for (u16 i = 0; i < 256; ++i)
        id[i] = inw(port + DAT);

    status = inb(port + STS);
    if (status == 0 || (status & (BSY | ERROR | DF)))
        return false;

    if (!(id[49] & 0x0200) || !(id[83] & 0x0400))
        return false;

    bool supported_valid = (id[83] & 0xC000U) == 0x4000U;
    bool enabled_valid = (id[87] & 0xC000U) == 0x4000U;
    bool write_cache_enabled = enabled_valid
        ? (id[85] & 0x0020U) != 0
        : (id[82] & 0x0020U) != 0;

    if (write_cache_enabled) {
        disk_flush_flags[disk] |= DISK_WRITE_CACHE_ENABLED;

        if (supported_valid) {
            if ((id[83] & 0x2000U) &&
                (!enabled_valid || (id[86] & 0x2000U)))
                disk_flush_flags[disk] |= DISK_FLUSH_CACHE_EXT;

            if ((id[83] & 0x1000U) &&
                (!enabled_valid || (id[86] & 0x1000U)))
                disk_flush_flags[disk] |= DISK_FLUSH_CACHE;
        }
    }

    *blocks = (u64)id[100] |
              ((u64)id[101] << 16) |
              ((u64)id[102] << 32) |
              ((u64)id[103] << 48);

    if (*blocks == 0)
        return false;

    disk_capacity[disk] = *blocks;
    return true;
}

static bool ata_read_sector_raw(u64 LBA, void *buffer, unsigned int disk) {
    if (!buffer)
        return false;
    if (!ata_request_valid(LBA, 1, disk))
        return disk_read_failed(buffer, "Disk: rejected a sector read request.");

    u16 *buf = (u16 *)buffer;
    u16 port = disk >= 2 ? SECOND : PRIMARY;
    u8 select = disk % 2 ? 0xF0 : 0xE0;

    if (!ata_select_drive(port, select))
        return disk_read_failed(buffer, "Disk: drive unavailable before sector read.");
    outb(port + SEC, 0);
    outb(port + LBALO, (u8)(LBA >> 24));
    outb(port + LBAMID, (u8)(LBA >> 32));
    outb(port + LBAHI, (u8)(LBA >> 40));
    outb(port + SEC, 1);
    outb(port + LBALO, (u8)LBA);
    outb(port + LBAMID, (u8)(LBA >> 8));
    outb(port + LBAHI, (u8)(LBA >> 16));
    outb(port + CMD, READ);

    if (!ata_wait_not_busy(port) || !ata_wait_drq(port))
        return disk_read_failed(buffer, "Disk: sector read timed out or reported an ATA error.");

    for (u16 i = 0; i < 256; ++i)
        buf[i] = inw(port + DAT);

    if (!ata_wait_not_busy(port))
        return disk_read_failed(buffer, "Disk: sector read did not finish before timeout.");
    u8 final_status = inb(port + STS);
    if (final_status == 0 || (final_status & (BSY | ERROR | DF)))
        return disk_read_failed(buffer, "Disk: sector read failed its final status check.");

    return true;
}

static bool ata_write_sector_raw(u64 LBA, const void *buffer, unsigned int disk) {
    if (!buffer || !ata_request_valid(LBA, 1, disk)) {
        diagnostics_log("Disk: rejected a sector write request.");
        return false;
    }

    const u16 *buf = (const u16 *)buffer;
    u16 port = disk >= 2 ? SECOND : PRIMARY;
    u8 select = disk % 2 ? 0xF0 : 0xE0;

    if (!ata_select_drive(port, select)) {
        diagnostics_log("Disk: drive unavailable before sector write.");
        return false;
    }
    outb(port + SEC, 0);
    outb(port + LBALO, (u8)(LBA >> 24));
    outb(port + LBAMID, (u8)(LBA >> 32));
    outb(port + LBAHI, (u8)(LBA >> 40));
    outb(port + SEC, 1);
    outb(port + LBALO, (u8)LBA);
    outb(port + LBAMID, (u8)(LBA >> 8));
    outb(port + LBAHI, (u8)(LBA >> 16));
    outb(port + CMD, WRITE);

    if (!ata_wait_not_busy(port) || !ata_wait_drq(port)) {
        diagnostics_log("Disk: sector write timed out or reported an ATA error before data transfer.");
        return false;
    }

    for (u16 i = 0; i < 256; ++i)
        outw(port + DAT, buf[i]);

    if (!ata_wait_not_busy(port)) {
        diagnostics_log("Disk: sector write did not finish before timeout.");
        return false;
    }
    u8 final_status = inb(port + STS);
    if (final_status == 0 || (final_status & (BSY | ERROR | DF))) {
        diagnostics_log("Disk: sector write failed its final status check.");
        return false;
    }

    return true;
}

static bool ata_read_sectors_raw(u64 LBA, u16 count, void *buffer, unsigned int disk) {
    if (!buffer || !ata_request_valid(LBA, count, disk))
        return false;

    u16 *buf = (u16 *)buffer;
    u16 port = disk >= 2 ? SECOND : PRIMARY;
    u8 outcmd = disk % 2 ? 0xF0 : 0xE0;

    if (!ata_select_drive(port, outcmd)) {
        memset(buffer, 0, (size_t)count * SECTOR_SIZE);
        diagnostics_log("Disk: multi-sector read timed out before command issue.");
        return false;
    }

    outb(port + SEC, (u8)(count >> 8));
    outb(port + LBALO, (u8)(LBA >> 24));
    outb(port + LBAMID, (u8)(LBA >> 32));
    outb(port + LBAHI, (u8)(LBA >> 40));
    outb(port + SEC, (u8)count);
    outb(port + LBALO, (u8)LBA);
    outb(port + LBAMID, (u8)(LBA >> 8));
    outb(port + LBAHI, (u8)(LBA >> 16));
    outb(port + CMD, READ);

    for (u32 sector = 0; sector < count; ++sector) {
        smalldelay();
        if (!ata_wait_drq(port)) {
            memset(buffer, 0, (size_t)count * SECTOR_SIZE);
            diagnostics_log("Disk: multi-sector read timed out or reported an ATA error.");
            return false;
        }
        for (u32 word = 0; word < 256; ++word)
            buf[sector * 256 + word] = inw(port + DAT);
    }

    if (!ata_wait_not_busy(port)) {
        memset(buffer, 0, (size_t)count * SECTOR_SIZE);
        diagnostics_log("Disk: multi-sector read did not finish before timeout.");
        return false;
    }

    u8 status = inb(port + STS);
    if (status == 0 || (status & (BSY | ERROR | DF))) {
        memset(buffer, 0, (size_t)count * SECTOR_SIZE);
        diagnostics_log("Disk: multi-sector read ended with an ATA device error.");
        return false;
    }

    return true;
}

static bool ata_write_sectors_raw(u64 LBA, u16 count, const void *buffer, unsigned int disk) {
    if (!buffer || !ata_request_valid(LBA, count, disk))
        return false;

    const u16 *buf = (const u16 *)buffer;
    u16 port = disk >= 2 ? SECOND : PRIMARY;
    u8 outcmd = disk % 2 ? 0xF0 : 0xE0;

    if (!ata_select_drive(port, outcmd)) {
        diagnostics_log("Disk: multi-sector write timed out before command issue.");
        return false;
    }

    outb(port + SEC, (u8)(count >> 8));
    outb(port + LBALO, (u8)(LBA >> 24));
    outb(port + LBAMID, (u8)(LBA >> 32));
    outb(port + LBAHI, (u8)(LBA >> 40));
    outb(port + SEC, (u8)count);
    outb(port + LBALO, (u8)LBA);
    outb(port + LBAMID, (u8)(LBA >> 8));
    outb(port + LBAHI, (u8)(LBA >> 16));
    outb(port + CMD, WRITE);

    for (u32 sector = 0; sector < count; ++sector) {
        smalldelay();
        if (!ata_wait_drq(port)) {
            diagnostics_log("Disk: multi-sector write timed out or reported an ATA error.");
            return false;
        }
        for (u32 word = 0; word < 256; ++word)
            outw(port + DAT, buf[sector * 256 + word]);
    }

    if (!ata_wait_not_busy(port)) {
        diagnostics_log("Disk: multi-sector write did not finish before timeout.");
        return false;
    }

    u8 status = inb(port + STS);
    if (status == 0 || (status & (BSY | ERROR | DF))) {
        diagnostics_log("Disk: multi-sector write ended with an ATA device error.");
        return false;
    }

    return true;
}



static bool ata_flush_cache_command(unsigned int disk, u8 command) {
    u16 port = disk >= 2 ? SECOND : PRIMARY;
    u8 select = disk % 2 ? 0xF0 : 0xE0;

    if (!ata_select_drive(port, select))
        return false;

    outb(port + CMD, command);

    if (!ata_wait_not_busy(port))
        return false;

    u8 status = inb(port + STS);
    return status != 0 && status != 0xFF &&
        !(status & (BSY | ERROR | DF));
}

static bool disk_flush_one(unsigned int disk) {
    if (disk >= DISKS || disk_capacity[disk] == 0)
        return false;

    u8 flags = disk_flush_flags[disk];
    if (!(flags & DISK_WRITE_CACHE_ENABLED))
        return true;

    bool flushed = false;
    if (flags & DISK_FLUSH_CACHE_EXT)
        flushed = ata_flush_cache_command(disk, 0xEA);
    if (!flushed && (flags & DISK_FLUSH_CACHE))
        flushed = ata_flush_cache_command(disk, 0xE7);
    return flushed;
}

u32 disk_flush_all(void) {
    u32 failures = 0;
    for (unsigned int disk = 0; disk < DISKS; ++disk) {
        if (!disk_capacity[disk] ||
            !(disk_flush_flags[disk] & DISK_WRITE_CACHE_ENABLED))
            continue;
        u32 block_id = 0;
        bool flushed = disk_block_device_id(disk, &block_id)
            ? block_flush(block_id) : disk_flush_one(disk);
        if (!flushed) {
            diagnostics_log("Disk: cached writes could not be flushed during shutdown.");
            ++failures;
        }
    }
    return failures;
}

static bool ata_block_read(void *context, u64 lba, u32 count, void *buffer) {
    unsigned int disk = *(unsigned int *)context;
    return ata_read_sectors_raw(lba, (u16)count, buffer, disk);
}

static bool ata_block_write(void *context, u64 lba, u32 count, const void *buffer) {
    unsigned int disk = *(unsigned int *)context;
    return ata_write_sectors_raw(lba, (u16)count, buffer, disk);
}

static bool ata_block_flush(void *context) {
    unsigned int disk = *(unsigned int *)context;
    return disk_flush_one(disk);
}

bool disk_block_device_id(unsigned int disk, u32 *id) {
    if (disk >= DISKS || !id || !disk_block_registered[disk])
        return false;
    *id = disk_block_ids[disk];
    return true;
}

static void disk_register_block_devices(void) {
    if (!block_init())
        return;
    const block_device_operations operations = {
        .sector_count = 0,
        .sector_size = SECTOR_SIZE,
        .read = ata_block_read,
        .write = ata_block_write,
        .flush = ata_block_flush
    };

    for (unsigned int disk = 0; disk < DISKS; ++disk) {
        if (!disk_capacity[disk] || disk_block_registered[disk])
            continue;
        block_device_operations device = operations;
        device.sector_count = disk_capacity[disk];
        disk_block_contexts[disk] = disk;
        if (block_register(&device, &disk_block_contexts[disk], &disk_block_ids[disk]))
            disk_block_registered[disk] = true;
    }
}

bool disk_read_sector(u64 LBA, void *buffer, unsigned int disk) {
    u32 id;
    if (disk_block_device_id(disk, &id))
        return block_read(id, LBA, 1, buffer);
    return ata_read_sector_raw(LBA, buffer, disk);
}

bool disk_write_sector(u64 LBA, const void *buffer, unsigned int disk) {
    u32 id;
    if (disk_block_device_id(disk, &id))
        return block_write(id, LBA, 1, buffer);
    return ata_write_sector_raw(LBA, buffer, disk);
}

bool readsectorpio(u64 LBA, u16 count, void *buffer, unsigned int disk) {
    u32 id;
    if (disk_block_device_id(disk, &id))
        return block_read(id, LBA, count, buffer);
    return ata_read_sectors_raw(LBA, count, buffer, disk);
}

bool writesectorpio(u64 LBA, u16 count, void *buffer, unsigned int disk) {
    u32 id;
    if (disk_block_device_id(disk, &id))
        return block_write(id, LBA, count, buffer);
    return ata_write_sectors_raw(LBA, count, buffer, disk);
}

void init_disk(void) {
    disktable = malloc(sizeof(diskdata) * DISKS);
    volumes = malloc(sizeof(volume_t) * LETTERS);

    if (!disktable || !volumes) {
        if (disktable) {
            free(disktable);
            disktable = 0;
        }
        if (volumes) {
            free(volumes);
            volumes = 0;
        }
        diagnostics_log("Disk: allocation of disk or volume tables failed.");
        return;
    }

    memset(disktable, 0, sizeof(diskdata) * DISKS);
    memset(volumes, 0, sizeof(volume_t) * LETTERS);

    for (unsigned int volume = 0; volume < LETTERS; ++volume)
        volumes[volume].disk = DISKS;

    for (unsigned int disk = 0; disk < DISKS; ++disk) {
        u64 detected_blocks = 0;
        if (disk_probe(disk, &detected_blocks))
            disktable[disk].blocks = detected_blocks;
    }

    disk_register_block_devices();

#ifndef ANGOS_ATA_TEST
    volume_manager_scan();
#endif
}
