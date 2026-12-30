#ifndef ANGOS_ELF32_H
#define ANGOS_ELF32_H

#include <types.h>
typedef struct x86_address_space x86_address_space;

#define ELF32_MAX_LOAD_SEGMENTS 16
#define ELF32_USER_BASE 0x10000U
#define ELF32_USER_LIMIT 0xC0000000U
#define ELF32_PAGE_SIZE 4096U
#define ELF32_SEGMENT_EXECUTE 1U
#define ELF32_SEGMENT_WRITE 2U
#define ELF32_SEGMENT_READ 4U

typedef struct {
    u32 file_offset, virtual_address, file_size, memory_size, alignment, flags;
} elf32_segment;

typedef struct {
    u32 entry, image_start, image_end, segment_count;
    elf32_segment segments[ELF32_MAX_LOAD_SEGMENTS];
} elf32_image;

bool elf32_validate(const void *data, size_t length, elf32_image *image);
/* Loads into a fresh address space. On failure, destroy that address space. */
bool elf32_load_image(const void *data, size_t length,
                      x86_address_space *space, elf32_image *image);
bool elf32_load_segment(const void *data, size_t length,
                        const elf32_segment *segment, void *destination,
                        size_t destination_size);

#endif
