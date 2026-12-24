#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include <vfs.h>

typedef struct {
    char last_path[VFS_PATH_MAX];
    char data[64];
    size_t size;
    bool directory;
    bool directory_read;
} mock_volume;

static bool mock_open(void *opaque,const char *path,u32 flags,void **handle){
    mock_volume *volume=opaque;
    (void)flags;
    if(volume->directory)return false;
    strncpy(volume->last_path,path,sizeof(volume->last_path)-1);
    *handle=volume;
    return true;
}
static size_t mock_read(void *opaque,void *handle,void *buffer,size_t size){
    mock_volume *volume=opaque;(void)handle;
    if(size>volume->size)size=volume->size;
    memcpy(buffer,volume->data,size);
    return size;
}
static size_t mock_write(void *opaque,void *handle,const void *buffer,size_t size){
    mock_volume *volume=opaque;(void)handle;
    if(size>sizeof(volume->data))return 0;
    memcpy(volume->data,buffer,size);volume->size=size;return size;
}
static int mock_seek(void *opaque,void *handle,long long offset,u32 origin){(void)opaque;(void)handle;(void)offset;(void)origin;return 0;}
static int mock_remove(void *opaque,const char *path){(void)opaque;(void)path;return 0;}
static int mock_mkdir(void *opaque,const char *path){(void)opaque;(void)path;return 0;}
static int mock_rmdir(void *opaque,const char *path){(void)opaque;(void)path;return 0;}
static int mock_rename(void *opaque,const char *path,const char *name){(void)opaque;(void)path;(void)name;return 0;}
static int mock_close(void *opaque,void *handle){(void)opaque;(void)handle;return 0;}
static bool mock_stat(void *opaque,const char *path,vfs_node_info *info){
    mock_volume *volume=opaque;
    if(strcmp(path,"")!=0 && strcmp(path,"file")!=0)return false;
    info->size=volume->size;
    info->type=VFS_NODE_FILE;
    return true;
}
static bool mock_opendir(void *opaque,const char *path,void **handle){
    mock_volume *volume=opaque;
    if(strcmp(path,"")!=0)return false;
    volume->directory=true;volume->directory_read=false;*handle=volume;return true;
}
static int mock_readdir(void *opaque,void *handle,vfs_dir_entry *entry){
    mock_volume *volume=opaque;(void)handle;
    if(!volume->directory)return -1;
    if(volume->directory_read)return 0;
    memset(entry,0,sizeof(*entry));
    strcpy(entry->name,"file");entry->type=VFS_NODE_FILE;entry->size=volume->size;
    volume->directory_read=true;return 1;
}
static int mock_closedir(void *opaque,void *handle){mock_volume *volume=opaque;(void)handle;volume->directory=false;return 0;}

static const vfs_operations operations={
    mock_open,mock_read,mock_write,mock_seek,mock_close,mock_stat,
    mock_remove,mock_mkdir,mock_rmdir,mock_rename,
    mock_opendir,mock_readdir,mock_closedir
};

int main(void){
    mock_volume volume={0};
    assert(vfs_init());
    assert(vfs_mount("/mnt/test/.",&operations,&volume));
    assert(!vfs_mount("/mnt/test",&operations,&volume));
    assert(!vfs_open("/mnt/test/../escape",VFS_OPEN_READ));
    assert(!vfs_open("mnt/test/file",VFS_OPEN_READ));

    vfs_file *file=vfs_open("/mnt/test//./file",VFS_OPEN_READ|VFS_OPEN_WRITE);
    assert(file);
    assert(strcmp(volume.last_path,"file")==0);
    assert(vfs_write(file,"data",4)==4);
    assert(vfs_seek(file,0,0)==0);
    assert(vfs_close(file)==0);
    assert(vfs_mkdir("/mnt/test/newdir")==0);
    assert(vfs_remove("/mnt/test")==-1);
    assert(vfs_rmdir("/mnt/test")==-1);
    assert(vfs_remove("/mnt/test/file")==0);
    assert(vfs_rename("/mnt/test/file","renamed")==0);

    vfs_node_info info;
    assert(vfs_stat("/mnt/test/file",&info));
    assert(info.size==4 && info.type==VFS_NODE_FILE);

    vfs_directory *directory=vfs_opendir("/mnt/test/");
    assert(directory);
    vfs_dir_entry entry;
    assert(vfs_readdir(directory,&entry)==1);
    assert(strcmp(entry.name,"file")==0);
    assert(vfs_readdir(directory,&entry)==0);
    assert(vfs_unmount("/mnt/test")==false);
    assert(vfs_closedir(directory)==0);

    vfs_operations read_only=operations;
    read_only.write=0;
    read_only.seek=0;
    read_only.remove=0;
    read_only.mkdir=0;
    read_only.rmdir=0;
    read_only.rename=0;
    mock_volume read_only_volume={0};
    assert(vfs_mount("/readonly",&read_only,&read_only_volume));
    file=vfs_open("/readonly/file",VFS_OPEN_READ);
    assert(file);
    assert(!vfs_open("/readonly/file",VFS_OPEN_WRITE));
    assert(vfs_write(file,"x",1)==0);
    assert(vfs_seek(file,0,0)==-1);
    assert(vfs_remove("/readonly/file")==-1);
    assert(vfs_close(file)==0);
    assert(vfs_unmount("/readonly"));
    assert(vfs_unmount("/mnt/test"));
    return 0;
}
