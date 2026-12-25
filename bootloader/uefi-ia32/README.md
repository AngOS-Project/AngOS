# IA-32 UEFI bootloader

**Status: Early implementation — kernel image discovery and validation.**

This target builds a separate 32-bit UEFI application named `BOOTIA32.EFI`. It uses the IA-32 PE/COFF machine type and the 32-bit UEFI calling convention. It is deliberately separate from the x86-64 Tosaithe loader.

The application obtains its own loaded-image device, opens that device's Simple File System volume, reads `\\AngOS-IA32.elf`, and validates the ELF32 header, load-segment file and memory ranges, physical/virtual alignment, and that the entry point belongs to an executable load segment.

It does not yet load ELF segments into physical memory, construct paging structures or the Tosaithe handoff, exit boot services, or transfer control to the kernel. It is not yet a bootable IA-32 system.

Build it with:

```sh
make ia32-uefi-loader
```
