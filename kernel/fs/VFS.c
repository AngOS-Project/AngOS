#include <types.h>
#include <string.h>
#include <stdlib.h>
#include <vfs.h>

typedef struct {
    bool used;
    char path[VFS_PATH_MAX];
    const vfs_operations *operations;
    void *context;
    u32 open_handles;
} vfs_mount_record;

struct vfs_file {
    vfs_mount_record *mount;
    void *handle;
};

struct vfs_directory {
    vfs_mount_record *mount;
    void *handle;
};

static vfs_mount_record mounts[VFS_MAX_MOUNTS];
static bool vfs_ready;

static bool vfs_normalize(const char *input, char output[VFS_PATH_MAX]) {
    if (!input || input[0] != '/')
        return false;

    u32 out = 1;
    u32 i = 0;
    output[0] = '/';

    while (input[i]) {
        while (input[i] == '/')
            ++i;
        if (!input[i])
            break;

        u32 start = i;
        while (input[i] && input[i] != '/') {
            if ((u8)input[i] < 32 || input[i] == '\\')
                return false;
            ++i;
        }

        u32 length = i - start;
        if (length == 1 && input[start] == '.')
            continue;
        if (length == 2 && input[start] == '.' && input[start + 1] == '.')
            return false;
        if (!length || out + length + (out > 1 ? 1U : 0U) >= VFS_PATH_MAX)
            return false;

        if (out > 1)
            output[out++] = '/';
        memcpy(output + out, input + start, length);
        out += length;
    }

    output[out] = '\0';
    return true;
}

static bool vfs_valid_ops(const vfs_operations *ops) {
    return ops && ops->open && ops->read && ops->close && ops->stat &&
        ops->opendir && ops->readdir && ops->closedir;
}

static vfs_mount_record *vfs_resolve(const char *path, const char **relative) {
    vfs_mount_record *best = 0;
    u32 best_length = 0;
    for (u32 i = 0; i < VFS_MAX_MOUNTS; ++i) {
        vfs_mount_record *mount = &mounts[i];
        if (!mount->used)
            continue;
        u32 length = 0;
        while (mount->path[length])
            ++length;
        bool root_mount = length == 1 && mount->path[0] == '/';
        bool matches = root_mount;
        if (!root_mount) {
            matches = true;
            for (u32 j = 0; j < length; ++j) {
                if (!path[j] || path[j] != mount->path[j]) {
                    matches = false;
                    break;
                }
            }
            if (!matches || (path[length] && path[length] != '/'))
                continue;
        }
        if (length < best_length)
            continue;
        best = mount;
        best_length = length;
    }
    if (best && relative) {
        const char *suffix = path +
            ((best_length == 1 && best->path[0] == '/') ? 1U : best_length);
        while (*suffix == '/')
            ++suffix;
        *relative = suffix;
    }
    return best;
}

bool vfs_init(void) {
    if (vfs_ready)
        return true;
    memset(mounts, 0, sizeof(mounts));
    vfs_ready = true;
    return true;
}

bool vfs_mount(const char *mount_path, const vfs_operations *operations, void *context) {
    if (!vfs_ready || !vfs_valid_ops(operations))
        return false;
    char normalized[VFS_PATH_MAX];
    if (!vfs_normalize(mount_path, normalized))
        return false;

    u32 free_slot = VFS_MAX_MOUNTS;
    for (u32 i = 0; i < VFS_MAX_MOUNTS; ++i) {
        if (mounts[i].used && strcmp(mounts[i].path, normalized) == 0)
            return false;
        if (!mounts[i].used && free_slot == VFS_MAX_MOUNTS)
            free_slot = i;
    }
    if (free_slot == VFS_MAX_MOUNTS)
        return false;

    vfs_mount_record *mount = &mounts[free_slot];
    memset(mount, 0, sizeof(*mount));
    memcpy(mount->path, normalized, strlen(normalized) + 1);
    mount->operations = operations;
    mount->context = context;
    mount->used = true;
    return true;
}

bool vfs_unmount(const char *mount_path) {
    if (!vfs_ready)
        return false;
    char normalized[VFS_PATH_MAX];
    if (!vfs_normalize(mount_path, normalized))
        return false;
    for (u32 i = 0; i < VFS_MAX_MOUNTS; ++i) {
        vfs_mount_record *mount = &mounts[i];
        if (!mount->used || strcmp(mount->path, normalized) != 0)
            continue;
        if (mount->open_handles)
            return false;
        memset(mount, 0, sizeof(*mount));
        return true;
    }
    return false;
}

vfs_file *vfs_open(const char *path, u32 flags) {
    if (!vfs_ready || !(flags & (VFS_OPEN_READ | VFS_OPEN_WRITE)) ||
        (flags & ~(VFS_OPEN_READ | VFS_OPEN_WRITE | VFS_OPEN_CREATE |
                   VFS_OPEN_TRUNCATE | VFS_OPEN_APPEND)) ||
        ((flags & (VFS_OPEN_CREATE | VFS_OPEN_TRUNCATE | VFS_OPEN_APPEND)) &&
         !(flags & VFS_OPEN_WRITE)))
        return 0;
    char normalized[VFS_PATH_MAX];
    const char *relative;
    if (!vfs_normalize(path, normalized))
        return 0;
    vfs_mount_record *mount = vfs_resolve(normalized, &relative);
    if (!mount || ((flags & VFS_OPEN_WRITE) && !mount->operations->write))
        return 0;
    vfs_file *file = malloc(sizeof(*file));
    if (!file)
        return 0;
    void *handle = 0;
    if (!mount->operations->open(mount->context, relative, flags, &handle) || !handle) {
        free(file);
        return 0;
    }
    file->mount = mount;
    file->handle = handle;
    ++mount->open_handles;
    return file;
}

size_t vfs_read(vfs_file *file, void *buffer, size_t size) {
    if (!file || !file->mount || !file->handle || !buffer || !size)
        return 0;
    return file->mount->operations->read(
        file->mount->context, file->handle, buffer, size);
}

size_t vfs_write(vfs_file *file, const void *buffer, size_t size) {
    if (!file || !file->mount || !file->handle || !buffer || !size ||
        !file->mount->operations->write)
        return 0;
    return file->mount->operations->write(
        file->mount->context, file->handle, buffer, size);
}

int vfs_seek(vfs_file *file, long long offset, u32 origin) {
    if (!file || !file->mount || !file->handle || origin > 2U ||
        !file->mount->operations->seek)
        return -1;
    return file->mount->operations->seek(
        file->mount->context, file->handle, offset, origin);
}

static int vfs_path_operation(
    const char *path,
    int operation,
    const char *new_name
) {
    if (!vfs_ready)
        return -1;
    char normalized[VFS_PATH_MAX];
    const char *relative;
    if (!vfs_normalize(path, normalized))
        return -1;
    vfs_mount_record *mount = vfs_resolve(normalized, &relative);
    if (!mount)
        return -1;
    switch (operation) {
        case 0:
            return mount->operations->remove
                ? mount->operations->remove(mount->context, relative) : -1;
        case 1:
            return mount->operations->mkdir
                ? mount->operations->mkdir(mount->context, relative) : -1;
        case 2:
            return mount->operations->rmdir
                ? mount->operations->rmdir(mount->context, relative) : -1;
        case 3:
            if (!mount->operations->rename || !new_name || !new_name[0] ||
                strcmp(new_name, ".") == 0 || strcmp(new_name, "..") == 0)
                return -1;
            for (u32 i = 0; new_name[i]; ++i) {
                if ((u8)new_name[i] < 32 || new_name[i] == '/' ||
                    new_name[i] == '\\' || i >= VFS_PATH_MAX - 1)
                    return -1;
            }
            return mount->operations->rename(mount->context, relative, new_name);
        default: return -1;
    }
}

int vfs_remove(const char *path) {
    return vfs_path_operation(path, 0, 0);
}

int vfs_mkdir(const char *path) {
    return vfs_path_operation(path, 1, 0);
}

int vfs_rmdir(const char *path) {
    return vfs_path_operation(path, 2, 0);
}

int vfs_rename(const char *path, const char *new_name) {
    return vfs_path_operation(path, 3, new_name);
}

int vfs_close(vfs_file *file) {
    if (!file || !file->mount || !file->handle)
        return -1;
    vfs_mount_record *mount = file->mount;
    int result = mount->operations->close(mount->context, file->handle);
    if (mount->open_handles)
        --mount->open_handles;
    memset(file, 0, sizeof(*file));
    free(file);
    return result;
}

bool vfs_stat(const char *path, vfs_node_info *info) {
    if (!vfs_ready || !info)
        return false;
    char normalized[VFS_PATH_MAX];
    const char *relative;
    if (!vfs_normalize(path, normalized))
        return false;
    vfs_mount_record *mount = vfs_resolve(normalized, &relative);
    return mount && mount->operations->stat(mount->context, relative, info);
}

vfs_directory *vfs_opendir(const char *path) {
    if (!vfs_ready)
        return 0;
    char normalized[VFS_PATH_MAX];
    const char *relative;
    if (!vfs_normalize(path, normalized))
        return 0;
    vfs_mount_record *mount = vfs_resolve(normalized, &relative);
    if (!mount)
        return 0;
    vfs_directory *directory = malloc(sizeof(*directory));
    if (!directory)
        return 0;
    void *handle = 0;
    if (!mount->operations->opendir(mount->context, relative, &handle) || !handle) {
        free(directory);
        return 0;
    }
    directory->mount = mount;
    directory->handle = handle;
    ++mount->open_handles;
    return directory;
}

int vfs_readdir(vfs_directory *directory, vfs_dir_entry *entry) {
    if (!directory || !directory->mount || !directory->handle || !entry)
        return -1;
    return directory->mount->operations->readdir(
        directory->mount->context, directory->handle, entry);
}

int vfs_closedir(vfs_directory *directory) {
    if (!directory || !directory->mount || !directory->handle)
        return -1;
    vfs_mount_record *mount = directory->mount;
    int result = mount->operations->closedir(mount->context, directory->handle);
    if (mount->open_handles)
        --mount->open_handles;
    memset(directory, 0, sizeof(*directory));
    free(directory);
    return result;
}
