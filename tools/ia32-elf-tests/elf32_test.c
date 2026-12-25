#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "elf32.h"

#define IMAGE_SIZE 256

static uint8_t image[IMAGE_SIZE];

static void make_valid_image(void)
{
    memset(image, 0, sizeof(image));
    ELF32_HEADER *header = (ELF32_HEADER *)image;
    header->ident[0] = 0x7F;
    header->ident[1] = 'E';
    header->ident[2] = 'L';
    header->ident[3] = 'F';
    header->ident[4] = 1;
    header->ident[5] = 1;
    header->ident[6] = 1;
    header->type = 2;
    header->machine = 3;
    header->version = 1;
    header->entry = 0xC0001000U;
    header->program_header_offset = sizeof(*header);
    header->header_size = sizeof(*header);
    header->program_header_size = sizeof(ELF32_PROGRAM_HEADER);
    header->program_header_count = 1;

    ELF32_PROGRAM_HEADER *segment =
        (ELF32_PROGRAM_HEADER *)(image + header->program_header_offset);
    segment->type = 1;
    segment->offset = 0x100;
    segment->virtual_address = 0xC0001000U;
    segment->physical_address = 0x00101000U;
    segment->file_size = 16;
    segment->memory_size = 0x1000;
    segment->flags = 5;
    segment->alignment = 0x1000;
}

int main(void)
{
    make_valid_image();
    assert(elf32_validate_kernel(image, sizeof(image)));
    assert(!elf32_validate_kernel(0, sizeof(image)));
    assert(!elf32_validate_kernel(image, sizeof(ELF32_HEADER) - 1));

    image[0] = 0;
    assert(!elf32_validate_kernel(image, sizeof(image)));

    make_valid_image();
    ((ELF32_PROGRAM_HEADER *)(image + sizeof(ELF32_HEADER)))->offset = 0xFFFFFFF0U;
    assert(!elf32_validate_kernel(image, sizeof(image)));

    make_valid_image();
    ((ELF32_PROGRAM_HEADER *)(image + sizeof(ELF32_HEADER)))->alignment = 3;
    assert(!elf32_validate_kernel(image, sizeof(image)));

    make_valid_image();
    ((ELF32_PROGRAM_HEADER *)(image + sizeof(ELF32_HEADER)))->flags = 4;
    assert(!elf32_validate_kernel(image, sizeof(image)));

    make_valid_image();
    ((ELF32_HEADER *)image)->program_header_offset = 0xFFFFFFF0U;
    assert(!elf32_validate_kernel(image, sizeof(image)));

    return 0;
}
