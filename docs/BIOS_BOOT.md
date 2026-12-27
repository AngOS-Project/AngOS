# AngOS Legacy BIOS bootloader

The BIOS bootloader is an AngOS-owned boot path. It does not use GRUB or another third-party boot manager.

The source directory is `bootloader/bios/`. Code and build identifiers use `bios`; platform documentation calls the firmware environment **Legacy BIOS**.

## Current implementation

The boot path loads the x86-64 ELF kernel and transfers control to its entry point:

1. The BIOS loads the FAT32 volume boot record, including its BPB, at physical address `0x7C00`.
2. Stage one tries INT 13h Extensions with retries, then falls back to one-sector CHS reads when extended disk access is unavailable or fails. It reads the next 16 sectors from disk LBA 1 to physical address `0x8000`.
3. Stage one transfers control to stage two. The disk-image builder requires the complete 16-sector stage-two image expected by the boot sector.
4. Stage two enables and verifies A20, collects up to 64 E820 memory-map entries, checks the required CPU features, and selects a supported VBE framebuffer mode.
5. Stage two loads `ANGOS.ELF` from the FAT32 root directory and validates the ELF64 header and loadable program headers.
6. The loader selects usable physical memory for the kernel image, copies each loadable segment, and clears the zero-initialized portions.
7. It builds bootstrap page tables with a 4 GiB identity map and a high-half kernel mapping, then enters x86-64 long mode.
8. It constructs the Tosaithe loader data, including the usable memory map, kernel mappings, and framebuffer information.
9. It switches to the kernel-declared stack and transfers control to the ELF entry point with the Tosaithe loader-data pointer.

The test image is a 64 MiB FAT32 superfloppy image. Its first sector is the stage-one volume boot record, sectors 1–16 contain stage two, and the root directory contains `ANGOS.ELF`.

## Build and test

Run from the repository root:

```sh
make bios-bootloader
make bios-image
make run-bios
make test-bios
```

The automated BIOS QEMU smoke test checks that the kernel enters initialization, initializes physical memory, GDT, IDT, paging and heap, receives timer interrupts, and completes kernel initialization.

## Current scope

The Legacy BIOS x86-64 path is a bootable kernel foundation and is verified in QEMU. That does not imply that every device, peripheral, or higher-level operating-system feature is complete. The BIOS loader also remains limited to its documented FAT32 image layout and kernel image-size constraints.
