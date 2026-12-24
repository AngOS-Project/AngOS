import pathlib
import struct
import subprocess
import sys
import tempfile

def u16(data, offset):
    return struct.unpack_from('<H', data, offset)[0]

def u32(data, offset):
    return struct.unpack_from('<I', data, offset)[0]

def entries(data):
    result = {}
    for offset in range(0, len(data), 32):
        e = data[offset:offset + 32]
        if not e[0]:
            break
        if e[0] == 0xE5:
            continue
        name = e[:8].decode('ascii').rstrip()
        ext = e[8:11].decode('ascii').rstrip()
        key = name + ('.' + ext if ext else '')
        cluster = (u16(e, 20) << 16) | u16(e, 26)
        result[key] = (e[11], cluster, u32(e, 28))
    return result

with tempfile.TemporaryDirectory() as temp:
    temp = pathlib.Path(temp)
    efi, kernel, image = temp/'efi', temp/'kernel', temp/'disk.img'
    efi.write_bytes(b'efi')
    kernel.write_bytes(b'kernel')
    subprocess.run([sys.executable, 'tools/make_fat32_test_disk.py', str(image),
                    str(efi), str(kernel), 'build/staged-apps'], check=True)
    with image.open('rb') as f:
        f.seek(2048 * 512)
        boot = f.read(512)
        data_start = 2048 + u16(boot, 14) + boot[16] * u32(boot, 36)
        def cluster(number):
            f.seek((data_start + number - 2) * 512)
            return f.read(512)
        root = entries(cluster(2))
        assert root['APPS'][0] == 0x10
        apps = entries(cluster(root['APPS'][1]))
        for name in ('HELLO.ELF','ARGS.ELF','EXITCODE.ELF','INPUT.ELF','FILES.ELF','PKG.ELF','HELLO.PKG'):
            expected = (pathlib.Path('build/staged-apps')/name).read_bytes()
            attr, start, size = apps[name]
            assert attr == 0x20 and size == len(expected)
            f.seek((data_start + start - 2) * 512)
            assert f.read(size) == expected
print('Native FAT32 staging test passed')
