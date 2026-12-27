# IA-32 UEFI bootloader

The IA-32 UEFI application is a separate 32-bit PE/COFF executable named `BOOTIA32.EFI`. It uses the IA-32 UEFI calling convention and loads the ELF32 kernel from the boot volume.

The loader validates the ELF32 image and its load segments, allocates the kernel at its linked physical addresses, copies segment contents, and clears BSS. It then builds the initial 32-bit page directory and high-half kernel page tables, constructs the Tosaithe loader data and memory map, retrieves the final EFI memory map, exits boot services, enables paging, and transfers control to the kernel entry point.

The IA-32 kernel target is built with:

```sh
make ia32-kernel
```

The UEFI application is built with:

```sh
make ia32-uefi-loader
```

The QEMU workflow builds both targets, creates a FAT32 boot disk, and checks that the kernel reports successful x86 foundation and timer initialization. A successful compile alone is not considered a successful boot.
