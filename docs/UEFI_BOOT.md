# AngOS UEFI boot paths

AngOS has separate UEFI applications for x86-64 and IA-32. Each application is a PE/COFF EFI executable and loads the matching ELF kernel from the FAT32 boot volume.

## x86-64

Source: `bootloader/uefi/`

The x86-64 loader reads and validates the ELF64 kernel, prepares its memory mappings and Tosaithe handoff data, captures the final EFI memory map, exits boot services, installs the kernel page tables and GDT, switches to the kernel stack, and transfers control to the kernel entry point.

The removable-media application path is:

```text
EFI/BOOT/BOOTX64.EFI
```

The kernel file is stored at the FAT32 volume root as `ANGOS.ELF`.

## IA-32

Source: `bootloader/uefi-ia32/`

Build both the IA-32 kernel and its UEFI application with:

```sh
make ARCH=x86 all
```

The separate targets are also available:

```sh
make ia32-kernel
make ia32-uefi-loader
make test-ia32-elf
```

The IA-32 loader validates the ELF32 kernel, allocates and copies its loadable segments, clears BSS, creates an initial 32-bit page directory with identity mappings for loader memory and high-half page tables for the kernel, and builds the Tosaithe memory and kernel mapping arrays. It then obtains the final EFI memory map, calls `ExitBootServices`, enables paging, and jumps to the 32-bit kernel entry with the loader-data pointer in EAX.

The removable-media application path is:

```text
EFI/BOOT/BOOTIA32.EFI
```

The kernel file is stored at the FAT32 volume root as `ANGOS32.ELF`.

## Runtime verification

The automated workflows build the matching kernel and EFI application, create a FAT32 boot disk, and run QEMU with the corresponding UEFI firmware:

- `.github/workflows/uefi-bootloader.yml` boots x86-64 UEFI and requires the kernel's physical-memory, GDT, IDT, paging/heap, timer-interrupt, and initialization-complete checkpoints.
- `.github/workflows/ia32-uefi-bootloader.yml` boots IA-32 UEFI and requires the kernel's x86 foundation and timer initialization markers.

The test scripts are `tools/test_uefi_boot.py` and `tools/test_ia32_uefi_boot.py`. They fail if the expected kernel output is missing or the test kernel reports a panic. A successful compile or link by itself is not counted as a successful boot.
