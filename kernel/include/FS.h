#ifndef FS_H
#define FS_H
#include <types.h>
#include <disk.h>
#include <stdio.h>

#define FILENAME_LENGTH 256

#define FMKDIR_OK 1
#define FMKDIR_NO_SPACE 0
#define FMKDIR_INVALID -1
#define FMKDIR_IO_ERROR -2
#define FMKDIR_EXISTS -3


extern FILE *files;

int fmkdir(char *path);

u32 fs_shutdown(void);

bool fs_volume_busy(unsigned int volume);
void fs_volume_invalidate(unsigned int volume);

#endif
