#ifndef ANGOS_VFS_H
#define ANGOS_VFS_H

#include <types.h>

#define VFS_PATH_MAX 256U
#define VFS_MAX_MOUNTS 16U
#define VFS_NODE_FILE 1U
#define VFS_NODE_DIRECTORY 2U

#define VFS_OPEN_READ 0x01U
#define VFS_OPEN_WRITE 0x02U
#define VFS_OPEN_CREATE 0x04U
#define VFS_OPEN_TRUNCATE 0x08U
#define VFS_OPEN_APPEND 0x10U

typedef struct {
    u64 size;
    u32 type;
} vfs_node_info;

typedef struct {
    char name[ VFS_PATH_MAX ];
    u64 size;
    u32 type;
} vfs_dir_entry;

typedef struct {
    bool (*open)(void *context, const char *path, u32 flags, void **handle);
    size_t (*read)(void *context, void *handle, void *buffer, size_t size);
    size_t (*write)(void *context, void *handle, const void *buffer, size_t size);
    int (*seek)(void *context, void *handle, long long offset, u32 origin);
    int (*close)(void *context, void *handle);
    bool (*stat)(void *context, const char *path, vfs_node_info *info);
    int (*remove)(void *context, const char *path);
    int (*mkdir)(void *context, const char *path);
    int (*rmdir)(void *context, const char *path);
    int (*rename)(void *context, const char *path, const char *new_name);
    bool (*opendir)(void *context, const char *path, void **handle);
    int (*readdir)(void *context, void *handle, vfs_dir_entry *entry);
    int (*closedir)(void *context, void *handle);
} vfs_operations;

typedef struct vfs_file vfs_file;
typedef struct vfs_directory vfs_directory;

bool vfs_init(void);
bool vfs_mount_volume(unsigned int volume);
bool vfs_unmount_volume(unsigned int volume);
bool vfs_mount(const char *mount_path, const vfs_operations *operations, void *context);
bool vfs_unmount(const char *mount_path);
vfs_file *vfs_open(const char *path, u32 flags);
size_t vfs_read(vfs_file *file, void *buffer, size_t size);
size_t vfs_write(vfs_file *file, const void *buffer, size_t size);
int vfs_seek(vfs_file *file, long long offset, u32 origin);
int vfs_remove(const char *path);
int vfs_mkdir(const char *path);
int vfs_rmdir(const char *path);
int vfs_rename(const char *path, const char *new_name);
int vfs_close(vfs_file *file);
bool vfs_stat(const char *path, vfs_node_info *info);
vfs_directory *vfs_opendir(const char *path);
int vfs_readdir(vfs_directory *directory, vfs_dir_entry *entry);
int vfs_closedir(vfs_directory *directory);

#endif
