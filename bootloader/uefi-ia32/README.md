# IA-32 UEFI bootloader

**Status: Partial implementation — kernel loading and boot handoff are implemented.**

This target builds a separate 32-bit UEFI application named `BOOTIA32.EFI`. It uses the IA-32 PE/COFF machine type and the 32-bit UEFI calling convention. It is deliberately separate from the x86-64 Tosaithe loader.

The application obtains its own loaded-image device, opens that device's Simple File System volume, reads `\\AngOS-IA32.elf`, and validates the ELF32 header, load-segment file and memory ranges, physical/virtual alignment, and executable entry point. It allocates each loadable segment at its requested physical address, copies its file contents, and clears its zero-initialized memory region.

The loader constructs a non-PAE page directory with identity mappings and higher-half kernel mappings, translates the final UEFI memory map into Tosaithe entries, exits boot services with map-key retries, and enters the kernel through an identity-mapped transition trampoline. Memory above 3 GiB is excluded from the IA-32 allocator handoff to avoid conflicts with higher-half mappings.

The loader and kernel build successfully in CI, but the complete firmware-to-kernel path has not yet been verified in QEMU or on physical hardware. IA-32 boot support should remain classified as partial until that runtime test succeeds.

Build it with:

```sh
make ia32-uefi-loader
```

To run the firmware smoke test with matching IA-32 OVMF code and variable-store images:

```sh
IA32_OVMF_CODE=/path/to/OVMF32_CODE.fd \
IA32_OVMF_VARS=/path/to/OVMF32_VARS.fd \
make ia32-uefi-smoke
```

The smoke test requires QEMU and checks the kernel foundation and timer serial milestones.
