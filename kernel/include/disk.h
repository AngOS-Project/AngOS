#ifndef DISK_H
#define DISK_H
#include <types.h>

#define MAX_OPEN_FILES 0x100
#define SECTOR_SIZE 512
#define LETTERS 26

typedef u64 LBA;

typedef enum {
    none,
    fat8,
    fat12,
    fat16,
    fat32
} FS;

typedef struct {
	LBA loc;
	LBA size;
	FS fs;
	void *fsdata;
} partinfo;

typedef struct {
	u64 blocks;
	partinfo parts[4];
} diskdata;

typedef struct {
	unsigned int disk;
	unsigned int partition;
} volume_t;

bool readsectorpio(u64 LBA, u16 count, void *buffer, unsigned int disk);
bool writesectorpio(u64 LBA, u16 count, void *buffer, unsigned int disk);
void init_disk();

extern diskdata *disktable;
extern volume_t *volumes;

bool disk_probe(unsigned int disk, u64 *blocks);
bool disk_block_device_id(unsigned int disk, u32 *id);
bool disk_read_sector(u64 LBA, void *buffer, unsigned int disk);
bool disk_write_sector(u64 LBA, const void *buffer, unsigned int disk);
bool fat_probe(unsigned int disk);

u32 disk_flush_all(void);

#endif
