#ifndef ANGOS_ELF64_H
#define ANGOS_ELF64_H

#include <types.h>

#define ELF64_MAX_HEADERS 128U
#define ELF64_MAX_LOAD_SEGMENTS 32U
#define ELF64_PAGE_SIZE 4096ULL
#define ELF64_USER_BASE 0x0000010000000000ULL
#define ELF64_USER_LIMIT 0x0000800000000000ULL
#define ELF64_MAX_IMAGE_SPAN (64ULL * 1024ULL * 1024ULL)

#define ELF64_OK 0
#define ELF64_INVALID -1
#define ELF64_UNSUPPORTED -2
#define ELF64_BOUNDS -3
#define ELF64_TOO_MANY_SEGMENTS -4
#define ELF64_LAYOUT -5

#define ELF64_SEGMENT_READ 0x04U
#define ELF64_SEGMENT_WRITE 0x02U
#define ELF64_SEGMENT_EXECUTE 0x01U

typedef struct {
    u64 file_offset;
    u64 virtual_address;
    u64 file_size;
    u64 memory_size;
    u64 alignment;
    u32 flags;
} elf64_segment;

typedef struct {
    u64 entry;
    u64 image_start;
    u64 image_end;
    u32 segment_count;
    elf64_segment segments[ELF64_MAX_LOAD_SEGMENTS];
} elf64_image;

int elf64_validate(const void *data, size_t length, elf64_image *image);
bool elf64_load_segment(
    const void *data,
    size_t length,
    const elf64_segment *segment,
    void *destination,
    size_t destination_size
);

#endif
