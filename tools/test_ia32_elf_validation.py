import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
SOURCE = r"""
#include <string.h>
#include "bootloader/uefi-ia32/src/elf32.h"

typedef struct {
    ELF32_HEADER header;
    ELF32_PROGRAM_HEADER segment;
    unsigned char payload[16];
} Image;

typedef struct {
    ELF32_HEADER header;
    ELF32_PROGRAM_HEADER segments[2];
    unsigned char payload[32];
} PairImage;

static Image valid_image(void)
{
    Image image = {0};
    memcpy(image.header.ident, "\177ELF\1\1\1", 7);
    image.header.type = 2;
    image.header.machine = 3;
    image.header.version = 1;
    image.header.entry = 0xC0200000U;
    image.header.program_header_offset = sizeof(image.header);
    image.header.header_size = sizeof(image.header);
    image.header.program_header_size = sizeof(image.segment);
    image.header.program_header_count = 1;
    image.segment.type = 1;
    image.segment.offset = offsetof(Image, payload);
    image.segment.virtual_address = 0xC0200000U;
    image.segment.physical_address = 0x00200000U;
    image.segment.file_size = sizeof(image.payload);
    image.segment.memory_size = 4096;
    image.segment.flags = 5;
    image.segment.alignment = 4;
    return image;
}

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)
#define REJECT(change) do { Image bad = valid_image(); change; \
    CHECK(!elf32_validate_kernel(&bad, sizeof(bad))); } while (0)

int main(void)
{
    Image good = valid_image();
    CHECK(elf32_validate_kernel(&good, sizeof(good)));
    CHECK(!elf32_validate_kernel(NULL, sizeof(good)));
    CHECK(!elf32_validate_kernel(&good, sizeof(good.header) - 1));
    REJECT(bad.header.ident[0] = 0);
    REJECT(bad.header.ident[4] = 2);
    REJECT(bad.header.machine = 62);
    REJECT(bad.header.program_header_offset = UINT32_MAX);
    REJECT(bad.header.program_header_offset++);
    REJECT(bad.header.program_header_count = 0);
    REJECT(bad.segment.type = 0);
    REJECT(bad.segment.file_size = 4097);
    REJECT(bad.segment.offset = UINT32_MAX);
    REJECT(bad.segment.physical_address = 0x000FF000U);
    REJECT(bad.segment.physical_address = 0xBFFFF000U; bad.segment.memory_size = 8192);
    REJECT(bad.segment.virtual_address = 0xFFFFF000U; bad.segment.memory_size = 8192);
    REJECT(bad.segment.physical_address++);
    REJECT(bad.segment.alignment = 3);
    REJECT(bad.segment.flags = 4);
    REJECT(bad.header.entry = 0xC0201000U);

    PairImage pair = {0};
    memcpy(pair.header.ident, "\\177ELF\\1\\1\\1", 7);
    pair.header.type = 2;
    pair.header.machine = 3;
    pair.header.version = 1;
    pair.header.entry = 0xC0200000U;
    pair.header.program_header_offset = sizeof(pair.header);
    pair.header.header_size = sizeof(pair.header);
    pair.header.program_header_size = sizeof(pair.segments[0]);
    pair.header.program_header_count = 2;
    pair.segments[0] = good.segment;
    pair.segments[0].offset = offsetof(PairImage, payload);
    pair.segments[1] = pair.segments[0];
    pair.segments[1].offset += 16;
    pair.segments[1].virtual_address += 0x2000U;
    pair.segments[1].physical_address += 0x2000U;
    CHECK(elf32_validate_kernel(&pair, sizeof(pair)));
    pair.segments[1].physical_address = pair.segments[0].physical_address + 0x800U;
    CHECK(!elf32_validate_kernel(&pair, sizeof(pair)));
    pair.segments[1].physical_address = pair.segments[0].physical_address + 0x2000U;
    pair.segments[1].virtual_address = pair.segments[0].virtual_address + 0x800U;
    CHECK(!elf32_validate_kernel(&pair, sizeof(pair)));
    return 0;
}
"""


class ELF32ValidationTests(unittest.TestCase):
    def test_loader_rejects_malformed_images(self):
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "test.c"
            executable = Path(directory) / "test"
            source.write_text(SOURCE)
            subprocess.run([
                "cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                "-fsanitize=undefined", "-fno-sanitize-recover=all",
                "-I", str(ROOT), str(source), "-o", str(executable),
            ], check=True)
            subprocess.run([str(executable)], check=True)


if __name__ == "__main__":
    unittest.main()
