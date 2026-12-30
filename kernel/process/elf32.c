#include <elf32.h>
#include <memory.h>
#include <string.h>
#include "../arch/x86/paging.h"

static u16 read16(const u8 *p) {
    return (u16)p[0] | ((u16)p[1] << 8);
}

static u32 read32(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8) |
        ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static bool range(u32 start, u32 size, size_t limit) {
    return start <= limit && size <= limit - start;
}

bool elf32_validate(const void *data, size_t length, elf32_image *image) {
    if (!data || !image || length < 52)
        return false;

    const u8 *p = data;
    if (p[0] != 0x7f || p[1] != 'E' || p[2] != 'L' || p[3] != 'F' ||
        p[4] != 1 || p[5] != 1 || p[6] != 1 ||
        read16(p + 16) != 2 || read16(p + 18) != 3 ||
        read32(p + 20) != 1 || read32(p + 36) != 0 ||
        read16(p + 40) != 52 ||
        read16(p + 42) != 32)
        return false;

    u32 entry = read32(p + 24);
    u32 phoff = read32(p + 28);
    u32 count = read16(p + 44);
    if (!count || count > 64 || phoff < 52 ||
        !range(phoff, count * 32, length))
        return false;

    elf32_image result = {0};
    result.entry = entry;
    result.image_start = ELF32_USER_LIMIT;
    bool executable = false;

    for (u32 i = 0; i < count; ++i) {
        const u8 *h = p + phoff + i * 32;
        u32 type = read32(h);
        if (type == 0 || type == 4 || type == 6 || type == 0x6474e551)
            continue;
        if (type != 1 || result.segment_count == ELF32_MAX_LOAD_SEGMENTS)
            return false;

        u32 off = read32(h + 4), va = read32(h + 8);
        u32 fs = read32(h + 16), ms = read32(h + 20);
        u32 flags = read32(h + 24), align = read32(h + 28);

        if ((flags & ~7U) || !(flags & ELF32_SEGMENT_READ) ||
            (flags & ELF32_SEGMENT_WRITE && flags & ELF32_SEGMENT_EXECUTE) ||
            !ms || fs > ms || !range(off, fs, length) ||
            va < ELF32_USER_BASE || !range(va, ms, ELF32_USER_LIMIT) ||
            (align > 1 && ((align & (align - 1)) ||
             ((va ^ off) & (align - 1)))))
            return false;

        u32 end = va + ms;
        u32 first = va & ~(ELF32_PAGE_SIZE - 1);
        u32 last = (end + ELF32_PAGE_SIZE - 1) & ~(ELF32_PAGE_SIZE - 1);
        for (u32 j = 0; j < result.segment_count; ++j) {
            const elf32_segment *s = &result.segments[j];
            u32 a = s->virtual_address & ~(ELF32_PAGE_SIZE - 1);
            u32 z = (s->virtual_address + s->memory_size +
                     ELF32_PAGE_SIZE - 1) & ~(ELF32_PAGE_SIZE - 1);
            if (first < z && a < last)
                return false;
        }

        elf32_segment *s = &result.segments[result.segment_count++];
        s->file_offset = off;
        s->virtual_address = va;
        s->file_size = fs;
        s->memory_size = ms;
        s->alignment = align;
        s->flags = flags;
        if (va < result.image_start) result.image_start = va;
        if (end > result.image_end) result.image_end = end;
        if ((flags & ELF32_SEGMENT_EXECUTE) && entry >= va && entry - va < fs)
            executable = true;
    }

    if (!executable || result.image_end - result.image_start > 64U * 1024 * 1024)
        return false;
    *image = result;
    return true;
}

bool elf32_load_image(const void *data, size_t length,
                      x86_address_space *space, elf32_image *image) {
    if (!data || !space || !image)
        return false;

    elf32_image validated;
    if (!elf32_validate(data, length, &validated))
        return false;

    const u8 *source = (const u8 *)data;
    for (u32 i = 0; i < validated.segment_count; ++i) {
        const elf32_segment *segment = &validated.segments[i];
        u32 segment_end = segment->virtual_address + segment->memory_size;
        u32 page_start = segment->virtual_address & ~(ELF32_PAGE_SIZE - 1U);
        u32 page_end = (segment_end + ELF32_PAGE_SIZE - 1U) &
                       ~(ELF32_PAGE_SIZE - 1U);

        for (u32 page = page_start; page < page_end;
             page += ELF32_PAGE_SIZE) {
            void *physical = phys_page_alloc_below(PHYS_DIRECT_MAP_LIMIT);
            if (!physical)
                return false;

            u8 *mapped = (u8 *)phys_to_virt(physical);
            memset(mapped, 0, ELF32_PAGE_SIZE);

            u32 copy_start = page > segment->virtual_address
                ? page : segment->virtual_address;
            u32 file_end = segment->virtual_address + segment->file_size;
            u32 copy_end = page + ELF32_PAGE_SIZE < file_end
                ? page + ELF32_PAGE_SIZE : file_end;

            if (copy_start < copy_end) {
                u32 source_offset = segment->file_offset +
                    (copy_start - segment->virtual_address);
                u32 target_offset = copy_start - page;
                memcpy(mapped + target_offset, source + source_offset,
                       copy_end - copy_start);
            }

            bool writable = (segment->flags & ELF32_SEGMENT_WRITE) != 0;
            if (!x86_address_space_map_user_page_flags(
                    space, physical, (void *)(uintptr_t)page, writable)) {
                phys_page_free(physical);
                return false;
            }
        }
    }

    *image = validated;
    return true;
}

bool elf32_load_segment(const void *data, size_t length,
                        const elf32_segment *segment, void *destination,
                        size_t destination_size) {
    if (!data || !segment || !destination ||
        segment->file_size > segment->memory_size ||
        segment->memory_size > destination_size ||
        !range(segment->file_offset, segment->file_size, length))
        return false;
    const u8 *src = data;
    u8 *dst = destination;
    for (u32 i = 0; i < segment->file_size; ++i)
        dst[i] = src[segment->file_offset + i];
    for (u32 i = segment->file_size; i < segment->memory_size; ++i)
        dst[i] = 0;
    return true;
}
