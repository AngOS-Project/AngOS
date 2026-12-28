#ifndef ANGOS_IA32_ELF32_H
#define ANGOS_IA32_ELF32_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint8_t ident[16];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
    uint32_t entry;
    uint32_t program_header_offset;
    uint32_t section_header_offset;
    uint32_t flags;
    uint16_t header_size;
    uint16_t program_header_size;
    uint16_t program_header_count;
    uint16_t section_header_size;
    uint16_t section_header_count;
    uint16_t section_name_index;
} ELF32_HEADER;

typedef struct {
    uint32_t type;
    uint32_t offset;
    uint32_t virtual_address;
    uint32_t physical_address;
    uint32_t file_size;
    uint32_t memory_size;
    uint32_t flags;
    uint32_t alignment;
} ELF32_PROGRAM_HEADER;

_Static_assert(sizeof(ELF32_HEADER) == 52, "Invalid ELF32 header layout");
_Static_assert(sizeof(ELF32_PROGRAM_HEADER) == 32, "Invalid ELF32 program header layout");

static int elf32_validate_kernel(const void *data, size_t size)
{
    if (!data || size < sizeof(ELF32_HEADER))
        return 0;

    const ELF32_HEADER *header = (const ELF32_HEADER *)data;
    if (header->ident[0] != 0x7F || header->ident[1] != 'E' ||
        header->ident[2] != 'L' || header->ident[3] != 'F' ||
        header->ident[4] != 1 || header->ident[5] != 1 ||
        header->ident[6] != 1 || header->type != 2 ||
        header->machine != 3 || header->version != 1 ||
        header->header_size != sizeof(ELF32_HEADER) ||
        header->program_header_size != sizeof(ELF32_PROGRAM_HEADER) ||
        !header->program_header_count || header->entry < 0xC0000000U)
        return 0;

    uint64_t table_end = (uint64_t)header->program_header_offset +
        (uint64_t)header->program_header_size * header->program_header_count;
    if (header->program_header_offset < sizeof(ELF32_HEADER) ||
        (header->program_header_offset & 3U) || table_end > size)
        return 0;

    const ELF32_PROGRAM_HEADER *segments =
        (const ELF32_PROGRAM_HEADER *)((const uint8_t *)data + header->program_header_offset);
    uint32_t loadable_segments = 0;
    int entry_is_executable = 0;

    for (uint32_t i = 0; i < header->program_header_count; ++i) {
        const ELF32_PROGRAM_HEADER *segment = &segments[i];
        if (segment->type != 1)
            continue;

        uint64_t file_end = (uint64_t)segment->offset + segment->file_size;
        uint64_t physical_end = (uint64_t)segment->physical_address + segment->memory_size;
        uint64_t virtual_end = (uint64_t)segment->virtual_address + segment->memory_size;
        uint32_t alignment = segment->alignment;

        if (!segment->memory_size || segment->file_size > segment->memory_size ||
            file_end > size || segment->physical_address < 0x00100000U ||
            physical_end > 0xC0000000ULL ||
            segment->virtual_address < 0xC0000000U ||
            virtual_end > 0x100000000ULL ||
            (segment->virtual_address & 0xFFFU) !=
                (segment->physical_address & 0xFFFU))
            return 0;

        if (alignment > 1 &&
            ((alignment & (alignment - 1U)) ||
             (segment->offset & (alignment - 1U)) !=
                (segment->virtual_address & (alignment - 1U))))
            return 0;

        for (uint32_t j = 0; j < i; ++j) {
            const ELF32_PROGRAM_HEADER *previous = &segments[j];
            if (previous->type != 1)
                continue;

            uint64_t previous_physical_end =
                (uint64_t)previous->physical_address + previous->memory_size;
            uint64_t previous_virtual_end =
                (uint64_t)previous->virtual_address + previous->memory_size;

            if ((segment->physical_address < previous_physical_end &&
                 previous->physical_address < physical_end) ||
                (segment->virtual_address < previous_virtual_end &&
                 previous->virtual_address < virtual_end))
                return 0;
        }

        if ((segment->flags & 1U) &&
            header->entry >= segment->virtual_address &&
            (uint64_t)header->entry < virtual_end)
            entry_is_executable = 1;

        ++loadable_segments;
    }

    return loadable_segments != 0 && entry_is_executable;
}

#endif
