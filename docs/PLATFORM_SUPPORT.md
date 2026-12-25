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
| IA-32 | `ia32` | Partial | 32-bit kernel ELF build and a separate IA-32 UEFI loader exist. ELF32 loadable segments are copied to their physical addresses, but paging setup and boot handoff are incomplete. |
| x86-16 | `x86-16` | Partial | 16-bit BIOS bootloader work exists, but there is no usable 16-bit kernel yet. |

## Boot methods and firmware

| Boot method / firmware | Status | Notes |
|---|---|---|
| UEFI x86-64 | Supported | AngOS's own Tosaithe UEFI bootloader is the current boot path. |
| UEFI IA-32 | Partial | A separate IA-32 UEFI application builds as PE32 and loads ELF32 segments into physical memory; paging setup, memory-map handoff, and kernel transfer remain incomplete. |
| Legacy BIOS | Partial | The AngOS-owned two-stage loader supports EDD with CHS fallback, verifies A20, collects E820, checks PAE/MSR/long-mode support, enables a VBE framebuffer, and loads/validates `ANGOS.ELF` from FAT32. ELF segment loading, page tables, mode transition, framebuffer mapping and TSBP handoff remain incomplete. |
| Legacy BIOS / x86-16 | Partial | The 16-bit real-mode stages provide firmware services for the x86-64 boot path; no standalone x86-16 kernel is implemented. |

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
- IA-32 foundations are not the same as a complete IA-32 bootable system.
- x86-16 and IA-32 are active development targets, but neither is currently a complete bootable platform.
- Status should be upgraded only when the corresponding build and runtime checks pass.
