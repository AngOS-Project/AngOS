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
| IA-32 | `ia32` | Partial | 32-bit kernel foundations and a dedicated link target are being developed. It is not yet a supported bootable target. |
| x86-16 | `x86-16` | Planned | Reserved architecture directory only. No kernel implementation or boot support. |
| IA-64 (Itanium) | `ia64` | Planned | Reserved architecture directory only. IA-64 is distinct from x86-64. No kernel implementation or boot support. |

## Boot methods and firmware

| Boot method / firmware | Status | Notes |
|---|---|---|
| UEFI x86-64 | Supported | AngOS's own Tosaithe UEFI bootloader is the current boot path. |
| UEFI IA-32 | Planned | Requires a separate IA-32 UEFI loader and a verified 32-bit handoff. |
| Legacy BIOS | Partial | AngOS's two-stage loader supports EDD with CHS fallback and retries, verifies A20, collects the E820 memory map and checks CPU support for PAE, MSR and long mode. Kernel loading, graphics setup, mode transition and TSBP handoff are not implemented. |
| UEFI IA-64 | Planned | Requires a dedicated IA-64 loader and kernel handoff. |
| Legacy 16-bit boot | Planned | Depends on a future x86-16 implementation. |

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
- The x86-16 and IA-64 directories are placeholders for future work. They must not be described as currently supported.
- Status should be upgraded only when the corresponding build and runtime checks pass.
