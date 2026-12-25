# IA-32 UEFI bootloader

**Status: Early implementation — application scaffold only.**

This target builds a separate 32-bit UEFI application named `BOOTIA32.EFI`. It uses the IA-32 PE/COFF machine type and the 32-bit UEFI calling convention. It is deliberately separate from the x86-64 Tosaithe loader.

The current application only verifies that it can enter through the UEFI application entry point and write to the firmware console. It does not yet load the IA-32 kernel, construct the Tosaithe handoff, or transfer control to the kernel.

Build it with:

```sh
make ia32-uefi-loader
```
