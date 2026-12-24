#include <types.h>
#include <elf64.h>

#define TEST_IMAGE_SIZE 512U

static void put16(u8 *data, u16 value) {
    data[0] = (u8)value;
    data[1] = (u8)(value >> 8);
}

static void put32(u8 *data, u32 value) {
    data[0] = (u8)value;
    data[1] = (u8)(value >> 8);
    data[2] = (u8)(value >> 16);
    data[3] = (u8)(value >> 24);
}

static void put64(u8 *data, u64 value) {
    for (u32 i = 0; i < 8; ++i)
        data[i] = (u8)(value >> (i * 8U));
}

static void build_header(u8 *image, u16 program_count) {
    image[0] = 0x7F;
    image[1] = 'E';
    image[2] = 'L';
    image[3] = 'F';
    image[4] = 2;
    image[5] = 1;
    image[6] = 1;
    put16(image + 16, 2);
    put16(image + 18, 62);
    put32(image + 20, 1);
    put64(image + 24, ELF64_USER_BASEU);
    put64(image + 32, 64);
    put16(image + 52, 64);
    put16(image + 54, 56);
    put16(image + 56, program_count);
}

static void build_load_header(
    u8 *header,
    u32 flags,
    u64 offset,
    u64 address,
    u64 file_size,
    u64 memory_size
) {
    put32(header, 1);
    put32(header + 4, flags);
    put64(header + 8, offset);
    put64(header + 16, address);
    put64(header + 24, address);
    put64(header + 32, file_size);
    put64(header + 40, memory_size);
    put64(header + 48, 0x100U);
}

int main(void) {
    u8 image[TEST_IMAGE_SIZE] = {0};
    elf64_image parsed;

    build_header(image, 1);
    build_load_header(image + 64, 5, 0x100, ELF64_USER_BASE, 4, 8);
    image[0x100] = 0x11;
    image[0x101] = 0x22;
    image[0x102] = 0x33;
    image[0x103] = 0x44;

    if (elf64_validate(image, sizeof(image), &parsed) != ELF64_OK ||
        parsed.entry != ELF64_USER_BASE ||
        parsed.segment_count != 1 ||
        parsed.image_start != ELF64_USER_BASE ||
        parsed.image_end != (ELF64_USER_BASE + 8U))
        return 1;

    u8 loaded[8];
    if (!elf64_load_segment(
            image,
            sizeof(image),
            &parsed.segments[0],
            loaded,
            sizeof(loaded)))
        return 2;

    if (loaded[0] != 0x11 || loaded[1] != 0x22 ||
        loaded[2] != 0x33 || loaded[3] != 0x44 ||
        loaded[4] != 0 || loaded[5] != 0 ||
        loaded[6] != 0 || loaded[7] != 0)
        return 3;

    image[0] = 0;
    if (elf64_validate(image, sizeof(image), &parsed) != ELF64_INVALID)
        return 4;
    image[0] = 0x7F;

    build_header(image, 1);
    build_load_header(image + 64, 7, 0x100, ELF64_USER_BASE, 4, 8);
    if (elf64_validate(image, sizeof(image), &parsed) != ELF64_LAYOUT)
        return 5;

    build_header(image, 1);
    build_load_header(image + 64, 5, 0x1FF, ELF64_USER_BASE, 8, 8);
    if (elf64_validate(image, sizeof(image), &parsed) != ELF64_BOUNDS)
        return 6;

    build_header(image, 1);
    build_load_header(image + 64, 5, 0x100, ELF64_USER_BASE, 9, 8);
    if (elf64_validate(image, sizeof(image), &parsed) != ELF64_BOUNDS)
        return 7;

    build_header(image, 2);
    build_load_header(image + 64, 5, 0x100, ELF64_USER_BASE, 4, 8);
    build_load_header(image + 120, 6, 0x108, (ELF64_USER_BASE + 4096U), 4, 8);
    put64(image + 24, ELF64_USER_BASE);
    if (elf64_validate(image, sizeof(image), &parsed) != ELF64_OK ||
        parsed.segment_count != 2)
        return 8;

    build_header(image, 2);
    build_load_header(image + 64, 5, 0x100, ELF64_USER_BASE, 4, 8);
    build_load_header(image + 120, 6, 0x108, (ELF64_USER_BASE + 8U), 4, 8);
    put64(image + 24, ELF64_USER_BASE);
    put64(image + 120 + 16, (ELF64_USER_BASE + 4U));
    if (elf64_validate(image, sizeof(image), &parsed) != ELF64_LAYOUT)
        return 9;

    build_header(image, 1);
    build_load_header(image + 64, 5, 0x100, ELF64_USER_BASE, 4, 8);
    put64(image + 24, (ELF64_USER_BASE + 0x100000U));
    if (elf64_validate(image, sizeof(image), &parsed) != ELF64_LAYOUT)
        return 10;

    build_header(image, 1);
    put16(image + 18, 3);
    build_load_header(image + 64, 5, 0x100, ELF64_USER_BASE, 4, 8);
    if (elf64_validate(image, sizeof(image), &parsed) != ELF64_INVALID)
        return 11;

    if (elf64_validate(image, 20, &parsed) != ELF64_INVALID)
        return 12;

    return 0;
}
