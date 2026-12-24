#include <types.h>
#include <elf64.h>

#define ELF64_HEADER_SIZE 64U
#define ELF64_PROGRAM_HEADER_SIZE 56U
#define ELF64_CLASS_64 2U
#define ELF64_DATA_LITTLE 1U
#define ELF64_VERSION_CURRENT 1U
#define ELF64_TYPE_EXEC 2U
#define ELF64_MACHINE_X86_64 62U
#define ELF64_PT_NULL 0U
#define ELF64_PT_LOAD 1U
#define ELF64_PT_NOTE 4U
#define ELF64_PT_PHDR 6U
#define ELF64_PT_GNU_STACK 0x6474E551U

static u16 elf64_read_u16(const u8 *data) {
    return (u16)data[0] | ((u16)data[1] << 8);
}

static u32 elf64_read_u32(const u8 *data) {
    return (u32)data[0] |
        ((u32)data[1] << 8) |
        ((u32)data[2] << 16) |
        ((u32)data[3] << 24);
}

static u64 elf64_read_u64(const u8 *data) {
    return (u64)data[0] |
        ((u64)data[1] << 8) |
        ((u64)data[2] << 16) |
        ((u64)data[3] << 24) |
        ((u64)data[4] << 32) |
        ((u64)data[5] << 40) |
        ((u64)data[6] << 48) |
        ((u64)data[7] << 56);
}

static bool elf64_range_valid(u64 start, u64 size, u64 limit) {
    return start <= limit && size <= limit - start;
}

static bool elf64_power_of_two(u64 value) {
    return value != 0 && (value & (value - 1U)) == 0;
}

static bool elf64_header_valid(const u8 *data, size_t length) {
    if (!data || length < ELF64_HEADER_SIZE)
        return false;

    if (data[0] != 0x7F || data[1] != 'E' ||
        data[2] != 'L' || data[3] != 'F')
        return false;

    if (data[4] != ELF64_CLASS_64 ||
        data[5] != ELF64_DATA_LITTLE ||
        data[6] != ELF64_VERSION_CURRENT)
        return false;

    if (elf64_read_u16(&data[16]) != ELF64_TYPE_EXEC ||
        elf64_read_u16(&data[18]) != ELF64_MACHINE_X86_64 ||
        elf64_read_u32(&data[20]) != ELF64_VERSION_CURRENT ||
        elf64_read_u16(&data[52]) != ELF64_HEADER_SIZE ||
        elf64_read_u16(&data[54]) != ELF64_PROGRAM_HEADER_SIZE)
        return false;

    return true;
}

int elf64_validate(const void *data_ptr, size_t length, elf64_image *image) {
    if (!data_ptr || !image)
        return ELF64_INVALID;

    const u8 *data = data_ptr;

    if (!elf64_header_valid(data, length))
        return ELF64_INVALID;

    u64 entry = elf64_read_u64(&data[24]);
    u64 program_offset = elf64_read_u64(&data[32]);
    u16 program_count = elf64_read_u16(&data[56]);

    if (program_count == 0 ||
        program_count > ELF64_MAX_HEADERS ||
        program_offset < ELF64_HEADER_SIZE ||
        !elf64_range_valid(
            program_offset,
            (u64)program_count * ELF64_PROGRAM_HEADER_SIZE,
            length))
        return ELF64_BOUNDS;

    elf64_image result = {0};
    result.entry = entry;
    result.image_start = ELF64_USER_LIMIT;
    result.image_end = ELF64_USER_BASE;

    for (u32 i = 0; i < program_count; ++i) {
        const u8 *header = &data[program_offset +
            (u64)i * ELF64_PROGRAM_HEADER_SIZE];

        u32 type = elf64_read_u32(&header[0]);
        if (type == ELF64_PT_NULL || type == ELF64_PT_NOTE ||
            type == ELF64_PT_PHDR || type == ELF64_PT_GNU_STACK)
            continue;

        if (type != ELF64_PT_LOAD)
            return ELF64_UNSUPPORTED;

        if (result.segment_count >= ELF64_MAX_LOAD_SEGMENTS)
            return ELF64_TOO_MANY_SEGMENTS;

        u32 flags = elf64_read_u32(&header[4]);
        u64 file_offset = elf64_read_u64(&header[8]);
        u64 virtual_address = elf64_read_u64(&header[16]);
        u64 file_size = elf64_read_u64(&header[32]);
        u64 memory_size = elf64_read_u64(&header[40]);
        u64 alignment = elf64_read_u64(&header[48]);

        if ((flags & ~(ELF64_SEGMENT_READ |
                       ELF64_SEGMENT_WRITE |
                       ELF64_SEGMENT_EXECUTE)) != 0 ||
            !(flags & ELF64_SEGMENT_READ) ||
            ((flags & ELF64_SEGMENT_WRITE) &&
             (flags & ELF64_SEGMENT_EXECUTE)))
            return ELF64_LAYOUT;

        if (memory_size == 0 || file_size > memory_size ||
            !elf64_range_valid(file_offset, file_size, length) ||
            virtual_address < ELF64_USER_BASE ||
            virtual_address >= ELF64_USER_LIMIT ||
            !elf64_range_valid(
                virtual_address,
                memory_size,
                ELF64_USER_LIMIT))
            return ELF64_BOUNDS;

        if (alignment > 1U &&
            (!elf64_power_of_two(alignment) ||
             (virtual_address & (alignment - 1U)) !=
             (file_offset & (alignment - 1U))))
            return ELF64_LAYOUT;

        u64 end = virtual_address + memory_size;
        u64 page_start = virtual_address & ~(ELF64_PAGE_SIZE - 1U);
        u64 page_end = (end + ELF64_PAGE_SIZE - 1U) &
            ~(ELF64_PAGE_SIZE - 1U);

        for (u32 j = 0; j < result.segment_count; ++j) {
            const elf64_segment *previous = &result.segments[j];
            u64 previous_end = previous->virtual_address + previous->memory_size;
            u64 previous_page_start =
                previous->virtual_address & ~(ELF64_PAGE_SIZE - 1U);
            u64 previous_page_end = (previous_end + ELF64_PAGE_SIZE - 1U) &
                ~(ELF64_PAGE_SIZE - 1U);

            if ((virtual_address < previous_end &&
                 previous->virtual_address < end) ||
                (page_start < previous_page_end &&
                 previous_page_start < page_end))
                return ELF64_LAYOUT;
        }

        elf64_segment *segment =
            &result.segments[result.segment_count++];

        segment->file_offset = file_offset;
        segment->virtual_address = virtual_address;
        segment->file_size = file_size;
        segment->memory_size = memory_size;
        segment->alignment = alignment;
        segment->flags = flags;

        if (virtual_address < result.image_start)
            result.image_start = virtual_address;
        if (end > result.image_end)
            result.image_end = end;
    }

    if (result.segment_count == 0 ||
        result.image_end <= result.image_start ||
        result.image_end - result.image_start > ELF64_MAX_IMAGE_SPAN)
        return ELF64_LAYOUT;

    bool entry_executable = false;
    for (u32 i = 0; i < result.segment_count; ++i) {
        const elf64_segment *segment = &result.segments[i];
        u64 end = segment->virtual_address + segment->memory_size;

        if ((segment->flags & ELF64_SEGMENT_EXECUTE) &&
            entry >= segment->virtual_address &&
            entry < end) {
            entry_executable = true;
            break;
        }
    }

    if (!entry_executable)
        return ELF64_LAYOUT;

    *image = result;
    return ELF64_OK;
}

bool elf64_load_segment(
    const void *data_ptr,
    size_t length,
    const elf64_segment *segment,
    void *destination,
    size_t destination_size
) {
    if (!data_ptr || !segment || !destination ||
        segment->file_size > segment->memory_size ||
        segment->memory_size > destination_size ||
        !elf64_range_valid(segment->file_offset, segment->file_size, length))
        return false;

    const u8 *source = data_ptr;
    u8 *target = destination;

    for (u64 i = 0; i < segment->file_size; ++i)
        target[i] = source[segment->file_offset + i];

    for (u64 i = segment->file_size; i < segment->memory_size; ++i)
        target[i] = 0;

    return true;
}
