# IA-32 UEFI bootloader

**Status: Runtime smoke test verified in QEMU; full IA-32 platform support remains partial.**

This target builds a separate 32-bit UEFI application named `BOOTIA32.EFI`. It uses the IA-32 PE/COFF machine type and the 32-bit UEFI calling convention. It is deliberately separate from the x86-64 Tosaithe loader.

The application obtains its own loaded-image device, opens that device's Simple File System volume, reads `\\AngOS-IA32.elf`, and validates the ELF32 header, load-segment file and memory ranges, physical/virtual alignment, and executable entry point. It allocates each loadable segment at its requested physical address, copies its file contents, and clears its zero-initialized memory region.

The loader constructs a non-PAE page directory with identity mappings and higher-half kernel mappings, translates the final UEFI memory map into Tosaithe entries, exits boot services with map-key retries, and enters the kernel through an identity-mapped transition trampoline. Memory above 3 GiB is excluded from the IA-32 allocator handoff to avoid conflicts with higher-half mappings.

CI builds the loader and kernel, creates matching IA-32 OVMF firmware, and boots the kernel in QEMU. The smoke test checks the IA-32 kernel foundation, verifies every kernel mapping resolves to its expected physical pages, and confirms PIT timer interrupts. This verifies the firmware-to-kernel handoff and initial paging setup in QEMU; physical hardware testing and broader IA-32 kernel feature coverage remain outstanding.

Build the IA-32 kernel and UEFI loader through the root architecture selector:

```sh
make ARCH=ia32 all
```

To build either artifact separately:

```sh
make ARCH=ia32 kernel
make ARCH=ia32 uefi
```

The dedicated `make ia32-kernel` and `make ia32-uefi-loader` targets remain available for focused builds.

To run the firmware smoke test with matching IA-32 OVMF code and variable-store images:

```sh
IA32_OVMF_CODE=/path/to/OVMF32_CODE.fd \
IA32_OVMF_VARS=/path/to/OVMF32_VARS.fd \
make ia32-uefi-smoke
```

The smoke test requires QEMU and checks the kernel foundation and timer serial milestones.
