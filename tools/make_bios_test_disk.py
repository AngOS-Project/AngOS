import pathlib
import struct
import sys

SECTOR_SIZE = 512
STAGE2_SECTORS = 16
IMAGE_SECTORS = 2880
KERNEL_HEADER_LBA = 17
KERNEL_DATA_LBA = 18
KERNEL_LIMIT = 0x60000
KERNEL_MAGIC = b"ANGKERN1"


def read_binary(path):
    return pathlib.Path(path).read_bytes()


def main():
    if len(sys.argv) not in (4, 5):
        raise SystemExit(
            "usage: make_bios_test_disk.py <stage1.bin> <stage2.bin> "
            "<output.img> [kernel.elf]"
        )

    stage1 = read_binary(sys.argv[1])
    stage2 = read_binary(sys.argv[2])

    if len(stage1) != SECTOR_SIZE:
        raise SystemExit("stage 1 must be exactly 512 bytes")
    if stage1[510:512] != b"\x55\xaa":
        raise SystemExit("stage 1 is missing the BIOS boot signature")
    if len(stage2) != SECTOR_SIZE * STAGE2_SECTORS:
        raise SystemExit("stage 2 must be exactly 8192 bytes")

    kernel = read_binary(sys.argv[4]) if len(sys.argv) == 5 else b""
    if kernel:
        if len(kernel) < 64 or len(kernel) > KERNEL_LIMIT:
            raise SystemExit(
                f"kernel ELF must be between 64 and {KERNEL_LIMIT} bytes"
            )
        if kernel[:7] != b"\x7fELF\x02\x01\x01":
            raise SystemExit("BIOS kernel image must be a little-endian ELF64 file")
        if struct.unpack_from("<H", kernel, 18)[0] != 62:
            raise SystemExit("BIOS kernel image must target x86-64")
        if struct.unpack_from("<H", kernel, 16)[0] != 2:
            raise SystemExit("BIOS kernel image must be an executable ELF file")

    sectors = (len(kernel) + SECTOR_SIZE - 1) // SECTOR_SIZE if kernel else 0
    required_sectors = KERNEL_DATA_LBA + sectors
    image_sectors = max(IMAGE_SECTORS, required_sectors)
    image = bytearray(image_sectors * SECTOR_SIZE)
    image[:SECTOR_SIZE] = stage1
    image[SECTOR_SIZE:SECTOR_SIZE * (1 + STAGE2_SECTORS)] = stage2

    if kernel:
        header = bytearray(SECTOR_SIZE)
        struct.pack_into("<8sIIII", header, 0, KERNEL_MAGIC,
                         len(kernel), sectors, 1, 24)
        header_offset = KERNEL_HEADER_LBA * SECTOR_SIZE
        image[header_offset:header_offset + SECTOR_SIZE] = header
        kernel_offset = KERNEL_DATA_LBA * SECTOR_SIZE
        image[kernel_offset:kernel_offset + len(kernel)] = kernel

    output = pathlib.Path(sys.argv[3])
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(image)
    if kernel:
        print(f"BIOS kernel image packed: {len(kernel)} bytes in {sectors} sectors")


if __name__ == "__main__":
    main()
