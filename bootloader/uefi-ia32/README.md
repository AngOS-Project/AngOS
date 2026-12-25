# IA-32 UEFI bootloader

**Status: Partial implementation — ELF32 kernel segments load into physical memory.**

This target builds a separate 32-bit UEFI application named `BOOTIA32.EFI`. It uses the IA-32 PE/COFF machine type and the 32-bit UEFI calling convention. It is deliberately separate from the x86-64 Tosaithe loader.

The application obtains its own loaded-image device, opens that device's Simple File System volume, reads `\\AngOS-IA32.elf`, and validates the ELF32 header, load-segment file and memory ranges, physical/virtual alignment, and executable entry point. It allocates each loadable segment at its requested physical address, copies its file contents, and clears its zero-initialized memory region.

It does not yet construct paging structures or the Tosaithe handoff, build the final memory map, exit boot services, or transfer control to the kernel. It is not yet a bootable IA-32 system.

Build it with:

```sh
make ia32-uefi-loader
```
