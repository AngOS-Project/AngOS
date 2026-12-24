#include <types.h>
#include <string.h>
#include <stdio.h>
#include <disk.h>
#include <Volume.h>
#include <vfs.h>

#define VFS_FAT_MOUNT_COUNT LETTERS

typedef struct {
    unsigned int volume;
} vfs_fat_context;

static vfs_fat_context fat_contexts[VFS_FAT_MOUNT_COUNT];
static bool fat_mount_active[VFS_FAT_MOUNT_COUNT];

static bool vfs_fat_path(const vfs_fat_context *context, const char *relative,
                         char output[VFS_PATH_MAX]) {
    if (!context || !relative)
        return false;
    volume_info info;
    if (!volume_get_info(context->volume, &info))
        return false;
    u32 used = 0;
    output[used++] = '|';
    output[used++] = info.letter;
    output[used++] = '/';
    while (*relative) {
        if (used >= VFS_PATH_MAX - 1)
            return false;
        output[used++] = *relative++;
    }
    output[used] = '\0';
    return true;
}

static bool vfs_fat_open(void *opaque, const char *path, u32 flags, void **handle) {
    vfs_fat_context *context = opaque;
    char full_path[VFS_PATH_MAX];
    if (!handle || !vfs_fat_path(context, path, full_path))
        return false;

    u8 mode = 0;
    if (flags & VFS_OPEN_READ) mode |= FOPEN_READ;
    if (flags & VFS_OPEN_WRITE) mode |= FOPEN_WRITE;
    if (flags & VFS_OPEN_CREATE) mode |= FOPEN_CREATE;
    if (flags & VFS_OPEN_TRUNCATE) mode |= FOPEN_TRUNCATE;
    if (flags & VFS_OPEN_APPEND) mode |= FOPEN_APPEND;

    FILE *file = fopen(full_path, mode);
    if (!file)
        return false;
    *handle = file;
    return true;
}

static size_t vfs_fat_read(void *context, void *handle, void *buffer, size_t size) {
    (void)context;
    return fread(buffer, size, (FILE *)handle);
}

static size_t vfs_fat_write(void *context, void *handle, const void *buffer, size_t size) {
    (void)context;
    return fwrite(buffer, size, (FILE *)handle);
}

static int vfs_fat_seek(void *context, void *handle, long long offset, u32 origin) {
    (void)context;
    return fseek((FILE *)handle, offset, (fpos_t)origin);
}

static int vfs_fat_close(void *context, void *handle) {
    (void)context;
    return fclose((FILE *)handle);
}

static bool vfs_fat_stat(void *opaque, const char *path, vfs_node_info *info) {
    vfs_fat_context *context = opaque;
    char full_path[VFS_PATH_MAX];
    if (!info || !vfs_fat_path(context, path, full_path))
        return false;

    DIR *directory = opendir(full_path);
    if (directory) {
        if (closedir(directory) != 0)
            return false;
        info->size = 0;
        info->type = VFS_NODE_DIRECTORY;
        return true;
    }

    FILE *file = fopen(full_path, FOPEN_READ);
    if (!file)
        return false;
    info->size = fsize(file);
    info->type = VFS_NODE_FILE;
    return fclose(file) == 0;
}

static int vfs_fat_remove(void *opaque, const char *path) {
    vfs_fat_context *context = opaque;
    char full_path[VFS_PATH_MAX];
    return vfs_fat_path(context, path, full_path) &&
        fremove(full_path) == FREMOVE_OK ? 0 : -1;
}

static int vfs_fat_mkdir(void *opaque, const char *path) {
    vfs_fat_context *context = opaque;
    char full_path[VFS_PATH_MAX];
    return vfs_fat_path(context, path, full_path) &&
        fnewdirectory(full_path) == FNEWDIRECTORY_OK ? 0 : -1;
}

static int vfs_fat_rmdir(void *opaque, const char *path) {
    vfs_fat_context *context = opaque;
    char full_path[VFS_PATH_MAX];
    return vfs_fat_path(context, path, full_path) &&
        fremovedirectory(full_path) == FREMOVEDIRECTORY_OK ? 0 : -1;
}

static int vfs_fat_rename(void *opaque, const char *path, const char *new_name) {
    vfs_fat_context *context = opaque;
    char full_path[VFS_PATH_MAX];
    return vfs_fat_path(context, path, full_path) &&
        frename(full_path, (char *)new_name) == FRENAME_OK ? 0 : -1;
}

static bool vfs_fat_opendir(void *opaque, const char *path, void **handle) {
    vfs_fat_context *context = opaque;
    char full_path[VFS_PATH_MAX];
    if (!handle || !vfs_fat_path(context, path, full_path))
        return false;
    DIR *directory = opendir(full_path);
    if (!directory)
        return false;
    *handle = directory;
    return true;
}

static int vfs_fat_readdir(void *context, void *handle, vfs_dir_entry *entry) {
    (void)context;
    dirent *source = readdir((DIR *)handle);
    if (!source)
        return 0;
    memset(entry, 0, sizeof(*entry));
    u32 i = 0;
    while (i < VFS_PATH_MAX - 1 && source->name[i]) {
        entry->name[i] = source->name[i];
        ++i;
    }
    entry->size = source->size;
    entry->type = source->type == DIRENT_DIR
        ? VFS_NODE_DIRECTORY : VFS_NODE_FILE;
    return 1;
}

static int vfs_fat_closedir(void *context, void *handle) {
    (void)context;
    return closedir((DIR *)handle);
}

static const vfs_operations fat_operations = {
    .open = vfs_fat_open,
    .read = vfs_fat_read,
    .write = vfs_fat_write,
    .seek = vfs_fat_seek,
    .close = vfs_fat_close,
    .stat = vfs_fat_stat,
    .remove = vfs_fat_remove,
    .mkdir = vfs_fat_mkdir,
    .rmdir = vfs_fat_rmdir,
    .rename = vfs_fat_rename,
    .opendir = vfs_fat_opendir,
    .readdir = vfs_fat_readdir,
    .closedir = vfs_fat_closedir
};

bool vfs_mount_volume(unsigned int volume) {
    if (volume >= VFS_FAT_MOUNT_COUNT)
        return false;
    if (fat_mount_active[volume])
        return true;
    volume_info info;
    if (!volume_get_info(volume, &info))
        return false;

    vfs_fat_context *context = &fat_contexts[volume];
    context->volume = volume;
    char mount_path[] = "/vol/A";
    mount_path[5] = info.letter;
    if (!vfs_mount(mount_path, &fat_operations, context))
        return false;
    fat_mount_active[volume] = true;
    return true;
}

bool vfs_unmount_volume(unsigned int volume) {
    if (volume >= VFS_FAT_MOUNT_COUNT)
        return false;
    if (!fat_mount_active[volume])
        return true;
    char mount_path[] = "/vol/A";
    mount_path[5] = (char)('A' + volume);
    if (!vfs_unmount(mount_path))
        return false;
    fat_mount_active[volume] = false;
    return true;
}
