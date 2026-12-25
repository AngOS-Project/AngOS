# x86-16 architecture

**Status: Partial — bootloader foundation only.**

AngOS has an initial two-stage legacy BIOS loader assembled in 16-bit real mode. The first stage loads the second stage through BIOS disk extensions, and the second stage currently reports that it has started.

There is not yet a 16-bit kernel, kernel image loader, memory layout, or kernel handoff. The existing IA-32 protected-mode kernel is a separate target and does not count as x86-16 support.

Build and validate the current loader with:

```sh
make x86-16-check
```

A successful check verifies the boot sector size and signature and the fixed second-stage image size. It does not verify execution in a BIOS emulator.
