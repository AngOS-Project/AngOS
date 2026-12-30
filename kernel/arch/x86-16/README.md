# x86-16 architecture

**Status: Partial — bootloader foundation only.**

AngOS has an initial two-stage legacy BIOS loader assembled in 16-bit real mode. The first stage loads the second stage through BIOS disk extensions, and the second stage reports that it has started. The stage-one to stage-two transfer is exercised by a QEMU smoke test.

There is not yet a 16-bit kernel, kernel image loader, memory layout, or kernel handoff. The existing IA-32 protected-mode kernel is a separate target and does not count as x86-16 support.

Build and validate the current loader with:

```sh
make x86-16-check
make bios-smoke
```

The first command checks the boot sector size and signature and the fixed second-stage image size. The second boots a separate test build in QEMU and verifies that stage two executes. Neither test verifies a 16-bit kernel, because one has not been implemented yet.
