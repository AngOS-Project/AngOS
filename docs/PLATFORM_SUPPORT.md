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
| IA-32 | `ia32` | Partial | 32-bit kernel ELF build and a separate IA-32 UEFI application scaffold exist. Kernel loading and boot handoff are not implemented. |
| x86-16 | `x86-16` | Partial | 16-bit BIOS bootloader work exists, but there is no usable 16-bit kernel yet. |

## Boot methods and firmware

| Boot method / firmware | Status | Notes |
|---|---|---|
| UEFI x86-64 | Supported | AngOS's own Tosaithe UEFI bootloader is the current boot path. |
| UEFI IA-32 | Partial | A separate IA-32 UEFI application scaffold builds as PE32; kernel loading and handoff remain incomplete. |
| Legacy BIOS | Partial | The AngOS-owned two-stage loader supports EDD with CHS fallback and retries, verifies A20, collects E820 memory, checks PAE/MSR/long-mode support and enables a VBE linear framebuffer. FAT32 kernel-file loading and ELF64 header validation are implemented. ELF segment loading, framebuffer mapping, mode transition and TSBP handoff remain incomplete. |
| Legacy BIOS / x86-16 | Partial | Stage-one disk loading and stage-two firmware discovery run in 16-bit real mode. There is no x86-16 kernel or completed x86-64 handoff yet. |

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
