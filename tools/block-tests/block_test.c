#include <assert.h>
#include <string.h>
#include <block.h>

typedef struct {
    unsigned char sectors[4][BLOCK_SECTOR_SIZE];
    u32 reads;
    u32 writes;
    u32 flushes;
} mock_disk;

static bool mock_read(void *opaque,u64 lba,u32 count,void *buffer){
    mock_disk *disk=opaque;
    if(lba>=4 || count>4-lba)return false;
    memcpy(buffer,disk->sectors[lba],count*BLOCK_SECTOR_SIZE);
    ++disk->reads;
    return true;
}

static bool mock_write(void *opaque,u64 lba,u32 count,const void *buffer){
    mock_disk *disk=opaque;
    if(lba>=4 || count>4-lba)return false;
    memcpy(disk->sectors[lba],buffer,count*BLOCK_SECTOR_SIZE);
    ++disk->writes;
    return true;
}

static bool mock_flush(void *opaque){
    mock_disk *disk=opaque;
    ++disk->flushes;
    return true;
}

int main(void){
    mock_disk disk={0};
    block_device_operations operations={
        .sector_count=4,
        .sector_size=BLOCK_SECTOR_SIZE,
        .read=mock_read,
        .write=mock_write,
        .flush=mock_flush
    };
    u32 id=0;
    block_device_info info;
    unsigned char input[BLOCK_SECTOR_SIZE];
    unsigned char output[BLOCK_SECTOR_SIZE];

    memset(input,0xA5,sizeof(input));
    assert(block_init());
    assert(!block_register(0,&disk,&id));
    assert(block_register(&operations,&disk,&id));
    assert(block_get_info(id,&info));
    assert(info.present && info.sector_count==4);
    assert(info.sector_size==BLOCK_SECTOR_SIZE);
    assert(block_read(id,2,1,output));
    assert(disk.reads==1);
    assert(block_read(id,2,1,output));
    assert(disk.reads==1);
    assert(block_write(id,2,1,input));
    assert(block_read(id,2,1,output));
    assert(memcmp(input,output,sizeof(input))==0);
    assert(disk.reads==1 && disk.writes==1);

    unsigned char pair[2 * BLOCK_SECTOR_SIZE];
    memset(pair,0x3C,sizeof(pair));
    assert(block_write(id,1,2,pair));
    assert(block_read(id,2,1,output));
    assert(memcmp(output,pair + BLOCK_SECTOR_SIZE,sizeof(output))==0);
    assert(disk.reads==2 && disk.writes==2);

    assert(block_flush(id));
    assert(disk.flushes==1);
    assert(!block_read(id,4,1,output));
    assert(!block_write(id,3,2,input));
    assert(!block_read(id,0,0,output));
    assert(!block_read(id,0,BLOCK_MAX_TRANSFER+1,output));
    assert(block_last_error()==BLOCK_ERROR_INVALID_ARGUMENT);
    assert(!block_get_info(BLOCK_DEVICE_MAX,&info));

    block_device_operations read_only=operations;
    read_only.write=0;
    read_only.flush=0;
    u32 read_only_id=0;
    assert(block_register(&read_only,&disk,&read_only_id));
    assert(!block_write(read_only_id,0,1,input));
    assert(block_last_error()==BLOCK_ERROR_READ_ONLY);
    assert(block_read(read_only_id,0,1,output));
    assert(block_flush(read_only_id));
    assert(!block_read(read_only_id,4,1,output));
    assert(block_last_error()==BLOCK_ERROR_OUT_OF_RANGE);
    return 0;
}
