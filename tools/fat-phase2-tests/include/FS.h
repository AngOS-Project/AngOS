#ifndef ANGOS_FAT_PHASE2_TEST_FS_H
#define ANGOS_FAT_PHASE2_TEST_FS_H
#include <types.h>
#include <disk.h>
bool fs_volume_busy(unsigned int volume);
void fs_volume_invalidate(unsigned int volume);
#endif
