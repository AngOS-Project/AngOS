# AngOS Legacy BIOS bootloader

The BIOS bootloader is an AngOS-owned boot path. It does not use GRUB or another third-party boot manager.

The source directory is \`bootloader/bios/\`. Code and build identifiers use \`bios\`; platform documentation calls the firmware environment **Legacy BIOS**.

## Disk layout

The raw disk image contains:

| Location | Contents |
|---|---|
| LBA 0 | 512-byte stage-one boot sector |
| LBA 1–16 | Fixed 8 KiB stage-two loader |
| LBA 17 | AngOS BIOS kernel-image header |
| LBA 18 onward | Contiguous ELF64 kernel file |

The stage-one loader checks INT 13h Extensions, reads the fixed stage-two range, and transfers control to it. Stage two collects the E820 memory map, reads the kernel image into reserved low memory, and switches to 32-bit protected mode for ELF validation and loading.

## Kernel loading and handoff

Stage two validates the ELF64 header and program-header table, loads each PT_LOAD segment into an E820-verified physical range, clears zero-filled segment tails, and checks the TSBP entry header and stack pointer.

It builds the x86-64 TSBP loader data, E820-derived memory map, and per-segment kernel mappings. It constructs PAE paging structures with a low identity map, a high-half direct map for the first 4 GiB, and a high-half mapping for the kernel. It then enables long mode and enters the kernel using the stack pointer supplied by the kernel's TSBP header.

Current constraints: the BIOS kernel image is limited to 384 KiB in the low-memory staging area; the kernel must use the current x86-64 higher-half base at \`0xFFFFFFFF80000000\`, 4 KiB ELF segment alignment, and a physical image range below 4 GiB. These limits are checked by the loader rather than silently truncating the image.

## Build and test

Run from the repository root:

\`\`\`sh
make bios-bootloader
make bios-image
make x86-16-check
make bios-smoke
make bios-kernel-smoke
\`\`\`

\`make bios-image\` requires the normal x86-64 kernel build and creates \`build/AngOS-bios.img\`. \`make bios-smoke\` checks stage-two execution and E820 collection. \`make bios-kernel-smoke\` boots the real ELF64 kernel image in QEMU and checks both loader handoff markers and kernel initialization milestones over the serial port.

The legacy BIOS path remains a separate boot method from UEFI. It currently boots the x86-64 kernel; a native x86-16 kernel is not implemented.
