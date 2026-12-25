import pathlib
import sys

SECTOR_SIZE = 512
STAGE2_SECTORS = 16
IMAGE_SECTORS = 2880


def read_binary(path):
    return pathlib.Path(path).read_bytes()


def main():
    if len(sys.argv) != 4:
        raise SystemExit(
            "usage: make_bios_test_disk.py <stage1.bin> <stage2.bin> <output.img>"
        )

    stage1 = read_binary(sys.argv[1])
    stage2 = read_binary(sys.argv[2])

    if len(stage1) != SECTOR_SIZE:
        raise SystemExit("stage 1 must be exactly 512 bytes")

    if stage1[510:512] != b"\x55\xaa":
        raise SystemExit("stage 1 is missing the BIOS boot signature")

    stage2_limit = SECTOR_SIZE * STAGE2_SECTORS
    if not stage2 or len(stage2) > stage2_limit:
        raise SystemExit("stage 2 must be between 1 and 8192 bytes")

    image = bytearray(IMAGE_SECTORS * SECTOR_SIZE)
    image[:SECTOR_SIZE] = stage1
    image[SECTOR_SIZE:SECTOR_SIZE + len(stage2)] = stage2

    output = pathlib.Path(sys.argv[3])
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(image)


if __name__ == "__main__":
    main()
