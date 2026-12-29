import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
source = r"""
#include <elf32.h>
static void put16(u8 *p, u16 n) { p[0]=n; p[1]=n>>8; }
static void put32(u8 *p, u32 n) {
    p[0]=n; p[1]=n>>8; p[2]=n>>16; p[3]=n>>24;
}
int main(void) {
    u8 b[128]={0}, out[8];
    elf32_image image;
    b[0]=127; b[1]='E'; b[2]='L'; b[3]='F'; b[4]=b[5]=b[6]=1;
    put16(b+16,2); put16(b+18,3); put32(b+20,1);
    put32(b+24,0x10000); put32(b+28,52);
    put16(b+40,52); put16(b+42,32); put16(b+44,1);
    put32(b+52,1); put32(b+56,84); put32(b+60,0x10000);
    put32(b+68,4); put32(b+72,8); put32(b+76,5); put32(b+80,4);
    b[84]=1; b[85]=2; b[86]=3; b[87]=4;
    if (!elf32_validate(b,sizeof b,&image)) return 1;
    if (!elf32_load_segment(b,sizeof b,&image.segments[0],out,sizeof out)) return 2;
    if (out[0]!=1 || out[3]!=4 || out[4]!=0 || out[7]!=0) return 3;
    put32(b+24,0x10008);
    if (elf32_validate(b,sizeof b,&image)) return 4;
    put32(b+24,0x10000); put32(b+68,9);
    if (elf32_validate(b,sizeof b,&image)) return 5;
    put32(b+68,4); put32(b+76,7);
    if (elf32_validate(b,sizeof b,&image)) return 6;
    put32(b+76,5); put32(b+56,126);
    if (elf32_validate(b,sizeof b,&image)) return 7;
    put32(b+56,84); put32(b+24,0x10004);
    if (elf32_validate(b,sizeof b,&image)) return 8;
    put32(b+24,0x10003);
    if (!elf32_validate(b,sizeof b,&image)) return 9;
    put32(b+36,1);
    if (elf32_validate(b,sizeof b,&image)) return 10;
    put32(b+36,0);
    if (!elf32_validate(b,sizeof b,&image)) return 11;
    return 0;
}
"""
with tempfile.TemporaryDirectory() as d:
    c = Path(d) / "test.c"
    exe = Path(d) / "test"
    c.write_text(source)
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                    "-I", str(root / "kernel/include"), str(c),
                    str(root / "kernel/process/elf32.c"), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
