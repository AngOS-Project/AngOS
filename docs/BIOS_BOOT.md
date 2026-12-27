# AngOS Legacy BIOS bootloader

The BIOS bootloader is an AngOS-owned boot path. It does not use GRUB or another third-party boot manager.

The source directory is `bootloader/bios/`. Code and build identifiers use `bios`; platform documentation calls the firmware environment **Legacy BIOS**.

## Current implementation

The current implementation establishes a two-stage disk boot path:

1. The BIOS loads the FAT32 volume boot record (including its BPB) at physical address `0x7C00`.
2. Stage one tries INT 13h Extensions with retries, then falls back to one-sector CHS reads when extended disk access is unavailable or fails. It reads the next 16 sectors from disk LBA 1 to physical address `0x8000`.
3. Stage one transfers control to stage two. The disk-image builder requires the complete 16-sector stage-two image expected by the boot sector.
4. Stage two requests A20 enablement through the fast A20 gate and verifies that the address line is active without leaving memory modified.
5. Stage two collects the BIOS E820 memory map into a fixed low-memory buffer at physical address `0x5000`, with a maximum of 128 entries. The entry count is stored at `0x4FF0`.
6. Stage two checks for CPUID, PAE, MSR and x86-64 long-mode support.
7. Stage two searches the VBE mode list for a supported 32-bit direct-color linear framebuffer mode, enables it, and records its physical base, dimensions, pitch and RGB masks.
8. Stage two reads `ANGOS.ELF` from the FAT32 root directory by following its FAT cluster chain, loads it at physical address `0x20000`, and validates the ELF64 little-endian x86-64 header.

The test image is a 64 MiB FAT32 superfloppy image. Its first sector is the stage-one volume boot record, sectors 1–16 contain stage two, the remaining reserved sectors contain FAT32 metadata, and the root directory contains `ANGOS.ELF`.

## Build

Run from the repository root:

```sh
make bios-bootloader
make bios-image
make run-bios
make test-bios
```

The resulting image is `build/AngOS-bios.img`. The smoke test boots it in QEMU, captures stage-two diagnostics through the debug console, and checks A20, E820 and CPU-feature results.

## Current limitations

This remains an early bootloader milestone, not a bootable AngOS installation. Stage two currently stops after firmware memory-map collection and CPU feature checks. Stage two builds bootstrap page tables with a 4 GiB identity map and a high-half alias, then enters x86-64 long mode. The transition emits a QEMU debug-console marker before halting.\n\nIt does not yet load the ELF program segments, map the framebuffer into the kernel's page tables, enter protected mode or long mode, construct the TSBP handoff structure, or transfer control to the kernel. The current real-mode kernel-file buffer is limited to `0x70000` bytes.

The next milestones are the x86-64 mode transition, ELF64 segment loading, page-table construction, framebuffer mapping and the TSBP handoff. BIOS-provided memory and disk information must be captured while real-mode BIOS services are still available.
