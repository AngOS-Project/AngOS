import math
import struct
import sys
from pathlib import Path

SECTOR_SIZE = 512
TOTAL_SECTORS = 131072
RESERVED_SECTORS = 32
FAT_COUNT = 2
FAT_SECTORS = 1024
DATA_START = RESERVED_SECTORS + FAT_COUNT * FAT_SECTORS
CLUSTER_COUNT = TOTAL_SECTORS - DATA_START
ROOT_CLUSTER = 2
END_OF_CHAIN = 0x0FFFFFFF


def put16(data, offset, value):
    struct.pack_into("<H", data, offset, value)


def put32(data, offset, value):
    struct.pack_into("<I", data, offset, value)


def make_directory_entry(name, extension, attributes, cluster=0, size=0):
    entry = bytearray(32)
    entry[:8] = name.upper().encode("ascii").ljust(8, b" ")[:8]
    entry[8:11] = extension.upper().encode("ascii").ljust(3, b" ")[:3]
    entry[11] = attributes
    put16(entry, 20, cluster >> 16)
    put16(entry, 26, cluster & 0xFFFF)
    put32(entry, 28, size)
    return bytes(entry)


def make_root_directory(kernel_cluster, kernel_size):
    entry = make_directory_entry("ANGOS", "ELF", 0x20, kernel_cluster, kernel_size)
    return (entry + bytes(32)).ljust(SECTOR_SIZE, b"\0")


def validate_boot_sector(stage1):
    expected = {
        11: (2, SECTOR_SIZE),
        14: (2, RESERVED_SECTORS),
        16: (1, FAT_COUNT),
        24: (2, 63),
        26: (2, 255),
        28: (4, 0),
        32: (4, TOTAL_SECTORS),
        36: (4, FAT_SECTORS),
        44: (4, ROOT_CLUSTER),
        48: (2, 17),
        50: (2, 18),
    }

    for offset, (size, value) in expected.items():
        actual = int.from_bytes(stage1[offset:offset + size], "little")
        if actual != value:
            raise SystemExit(f"stage-one BPB field at offset {offset} is {actual}, expected {value}")

    if stage1[13] != 1:
        raise SystemExit("stage-one BPB must use one sector per cluster")


def main():
    if len(sys.argv) != 5:
        raise SystemExit(
            "Usage: python tools/make_bios_test_disk.py STAGE1 STAGE2 KERNEL OUTPUT"
        )

    stage1_path, stage2_path, kernel_path, output_path = map(Path, sys.argv[1:])

    stage1 = stage1_path.read_bytes()
    stage2 = stage2_path.read_bytes()
    kernel = kernel_path.read_bytes()

    if len(stage1) != SECTOR_SIZE or stage1[510:512] != b"\x55\xAA":
        raise SystemExit("stage one must be a 512-byte BIOS boot sector with the 0xAA55 signature")

    validate_boot_sector(stage1)

    if len(stage2) != 16 * SECTOR_SIZE:
        raise SystemExit("stage two must be exactly 8192 bytes")

    if len(kernel) < 64 or kernel[:4] != b"\x7FELF":
        raise SystemExit("kernel must be a valid ELF image")

    if len(kernel) > 0x70000:
        raise SystemExit("kernel exceeds the BIOS real-mode loading buffer")

    if CLUSTER_COUNT < 65525 or CLUSTER_COUNT + 2 > FAT_SECTORS * (SECTOR_SIZE // 4):
        raise SystemExit("invalid FAT32 geometry")

    fat_entries = {
        0: 0x0FFFFFF8,
        1: 0xFFFFFFFF,
        ROOT_CLUSTER: END_OF_CHAIN,
    }
    cluster_data = {ROOT_CLUSTER: make_root_directory(0, 0)}
    next_cluster = ROOT_CLUSTER + 1

    cluster_total = math.ceil(len(kernel) / SECTOR_SIZE)
    first_kernel_cluster = next_cluster
    kernel_clusters = list(range(next_cluster, next_cluster + cluster_total))

    if kernel_clusters[-1] >= CLUSTER_COUNT + 2:
        raise SystemExit("kernel does not fit in the FAT32 volume")

    for index, cluster in enumerate(kernel_clusters):
        fat_entries[cluster] = (
            kernel_clusters[index + 1]
            if index + 1 < len(kernel_clusters)
            else END_OF_CHAIN
        )
        start = index * SECTOR_SIZE
        cluster_data[cluster] = kernel[start:start + SECTOR_SIZE].ljust(SECTOR_SIZE, b"\0")

    next_cluster += cluster_total
    cluster_data[ROOT_CLUSTER] = make_root_directory(first_kernel_cluster, len(kernel))

    fat = bytearray(FAT_SECTORS * SECTOR_SIZE)
    for cluster, value in fat_entries.items():
        put32(fat, cluster * 4, value)

    fsinfo = bytearray(SECTOR_SIZE)
    put32(fsinfo, 0, 0x41615252)
    put32(fsinfo, 484, 0x61417272)
    put32(fsinfo, 488, CLUSTER_COUNT - (next_cluster - ROOT_CLUSTER))
    put32(fsinfo, 492, next_cluster)
    put32(fsinfo, 508, 0xAA550000)

    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("wb") as image:
        image.truncate(TOTAL_SECTORS * SECTOR_SIZE)

        def write_sector(lba, data):
            image.seek(lba * SECTOR_SIZE)
            image.write(data)

        write_sector(0, stage1)
        image.seek(SECTOR_SIZE)
        image.write(stage2)
        write_sector(17, fsinfo)
        write_sector(18, stage1)
        write_sector(19, fsinfo)
        write_sector(RESERVED_SECTORS, fat)
        write_sector(RESERVED_SECTORS + FAT_SECTORS, fat)

        for cluster, data in cluster_data.items():
            lba = DATA_START + cluster - 2
            write_sector(lba, data)

    print(f"Created BIOS FAT32 disk: {output_path}")
    print(f"Image size: {TOTAL_SECTORS * SECTOR_SIZE} bytes")
    print(f"Kernel size: {len(kernel)} bytes in {cluster_total} clusters")
    print("The root directory contains ANGOS.ELF")


if __name__ == "__main__":
    main()
