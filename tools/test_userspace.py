import pathlib
import struct
import sys

BASE = 0x10000000000
LIMIT = 0x800000000000
PAGE = 4096

def check(path):
    data = path.read_bytes()
    assert data[:7] == b"\x7fELF\x02\x01\x01", path
    typ, machine = struct.unpack_from("<HH", data, 16)
    assert (typ, machine) == (2, 62), path
    entry, phoff = struct.unpack_from("<QQ", data, 24)
    entsize, count = struct.unpack_from("<HH", data, 54)
    assert entsize == 56 and 0 < count <= 128
    segments = []
    for i in range(count):
        kind, flags, offset, address, _, size, mem, align = struct.unpack_from(
            "<IIQQQQQQ", data, phoff + i * entsize)
        if kind != 1:
            continue
        assert flags in (4, 5, 6)
        assert 0 < mem and size <= mem and offset + size <= len(data)
        assert BASE <= address < LIMIT and address + mem <= LIMIT
        assert align and align & (align - 1) == 0
        assert address % align == offset % align
        start = address // PAGE
        end = (address + mem + PAGE - 1) // PAGE
        assert all(end <= s or start >= e for s, e, _, _ in segments)
        segments.append((start, end, address, flags))
    assert any(flags & 1 and start * PAGE <= entry < end * PAGE
               for start, end, _, flags in segments)
    assert any(flags == 6 for _, _, _, flags in segments)
    print(f"{path}: valid static x86-64 ELF")

for name in sys.argv[1:]:
    check(pathlib.Path(name))
