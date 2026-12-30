# AngOS platform support

This document records the platform capabilities that are implemented in the repository. A directory, placeholder, compile check, or planned design does not count as a supported platform.

Support status:
- **Supported**: implemented and verified through the relevant build or runtime test.
- **Partial**: some implementation exists, but the platform is not ready for normal use.
- **Planned**: reserved for future implementation.
- **Not supported**: no usable implementation is currently provided.

## CPU architectures

| Architecture | AngOS name | Status | Notes |
|---|---|---|---|
| x86-64 | `x86-64` | Supported | Current primary target. The canonical AngOS build selection is `ARCH=x86-64`. |
| IA-32 | `ia32` | Partial | Build with `make ARCH=ia32 all`. A 32-bit kernel foundation boots through the separate IA-32 UEFI loader. QEMU smoke testing covers foundation initialization, higher-half kernel page translations, and the PIT timer; broader kernel feature coverage and physical hardware validation remain outstanding. |
| x86-16 | `x86-16` | Partial | The two-stage real-mode BIOS loader is runtime-tested in QEMU, but there is no 16-bit kernel or kernel handoff yet. |

## Boot methods and firmware

| Boot method / firmware | Status | Notes |
|---|---|---|
| UEFI x86-64 | Supported | AngOS's own Tosaithe UEFI bootloader is the current boot path. |
| UEFI IA-32 | Supported | The separate PE32 loader reads and validates the ELF32 kernel, creates non-PAE mappings, hands over the final memory map, exits boot services, and transfers to the kernel. The complete boot path is exercised in CI using IA-32 OVMF and QEMU, including kernel page-translation and PIT timer checks; physical hardware testing has not yet been performed. |
| Legacy BIOS | Supported | The AngOS-owned two-stage BIOS loader collects E820, loads the x86-64 ELF64 kernel from its fixed disk image layout, builds TSBP memory and kernel maps, enables long mode and transfers control to the kernel. CI boots it in QEMU through physical-memory, paging/heap and PIT initialization. The current loader has a 384 KiB kernel-file limit and has not yet been tested on physical hardware. |
| Legacy BIOS / x86-16 | Partial | The real-mode stage-one and stage-two loader executes in QEMU. There is not yet a 16-bit kernel, kernel loader, or protected-mode transition. |

## Filesystems

| Filesystem | Status | Notes |
|---|---|---|
| FAT16 | Supported | FAT16 test-disk and runtime test artifacts exist in the repository. |
| FAT32 | Supported | FAT32 test-disk and runtime test artifacts exist in the repository. |
| FAT12 | Not confirmed | Do not assume support until dedicated tests verify it. |
| Other filesystems | Not supported | No other filesystem should be considered supported without implementation and tests. |

## Naming and toolchain identifiers

AngOS source directories, build targets, and user-facing architecture names use `x86-64`. The compiler target triple remains `x86_64-unknown-elf`, and ELF machine constants and QEMU executable names retain their externally defined spellings. These are toolchain and format identifiers, not AngOS architecture names; changing them would break compatibility with those tools and formats.

## Important distinctions

- CPU architecture support, firmware boot support, and filesystem support are separate capabilities. Supporting one does not imply support for the others.
- FAT support describes the filesystem implementation; it does not mean every firmware can boot from every FAT variant.
- A verified IA-32 UEFI boot path does not imply complete IA-32 kernel feature parity.
- Legacy BIOS support currently boots the x86-64 kernel; it does not imply that a native x86-16 kernel exists.
- Status should be upgraded only when the corresponding build and runtime checks pass.
