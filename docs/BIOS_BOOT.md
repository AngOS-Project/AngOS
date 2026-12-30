# AngOS Legacy BIOS bootloader

The BIOS bootloader is an AngOS-owned boot path. It does not use GRUB or another third-party boot manager.

The source directory is `bootloader/bios/`. Code and build identifiers use `bios`; platform documentation calls the firmware environment **Legacy BIOS**.

## Current implementation

The initial implementation establishes a two-stage disk boot path:

1. The BIOS loads the 512-byte stage-one boot sector at physical address `0x7C00`.
2. Stage one checks for INT 13h Extensions.
3. Stage one reads the next 16 sectors from disk LBA 1 to physical address `0x8000`.
4. Stage one transfers control to stage two.
5. Stage two prints a confirmation message and halts.

The test image is a raw 1.44 MiB disk image. Its first sector is stage one; the following 16 sectors contain stage two.

## Build and test

Run from the repository root:

```sh
make bios-bootloader
make bios-image
make x86-16-check
make bios-smoke
```

The normal boot image is `build/AngOS-bios.img`. The smoke test creates a separate test image at `build/AngOS-bios-smoke.img`.

`make x86-16-check` verifies the boot-sector size and signature and the fixed second-stage image size. `make bios-smoke` boots a test-only stage-two build in QEMU and checks its debug-console marker. This verifies that the BIOS read and stage-one transfer reach the second stage; it does not add test instrumentation to the normal `stage2.bin`.

## Current limitations

This is only the first bootloader milestone. It does not yet load the AngOS kernel, parse a filesystem, enter protected mode or long mode, construct the TSBP handoff structure, or transfer control to the kernel.

The next milestone is a reliable stage-two environment and kernel loading path, followed by the x86-64 mode transition and TSBP handoff. BIOS memory-map and disk services must be collected before leaving real mode.
