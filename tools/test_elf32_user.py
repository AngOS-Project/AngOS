import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
source = r"""
#include <elf32.h>
#include <memory.h>
struct x86_address_space { int unused; };
static u8 physical_pages[4][4096];
static u32 next_page = 1;
static u32 map_count, mapped_virtual;
static bool mapped_writable;
void *phys_page_alloc_below(u64 limit) {
    if (next_page >= 4 || (u64)next_page * 4096U >= limit) return 0;
    return (void *)(uintptr_t)(next_page++ * 4096U);
}
void *phys_to_virt(void *physical) {
    u32 index = (u32)((uintptr_t)physical / 4096U);
    return index && index < 4 ? physical_pages[index] : 0;
}
void phys_page_free(void *physical) { (void)physical; }
bool x86_address_space_map_user_page_flags(x86_address_space *space,
                                           void *physical, void *virtual_address,
                                           bool writable) {
    if (!space || !physical || !virtual_address) return false;
    ++map_count;
    mapped_virtual = (u32)(uintptr_t)virtual_address;
    mapped_writable = writable;
    return true;
}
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
    struct x86_address_space space = {0};
    elf32_image loaded;
    if (!elf32_load_image(b, sizeof b, &space, &loaded)) return 12;
    if (loaded.entry != 0x10000 || map_count != 1 ||
        mapped_virtual != 0x10000 || mapped_writable) return 13;
    if (physical_pages[1][0] != 1 || physical_pages[1][3] != 4 ||
        physical_pages[1][4] != 0 || physical_pages[1][4095] != 0) return 14;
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
