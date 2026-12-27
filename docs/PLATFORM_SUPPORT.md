# AngOS platform support

This document records platform capabilities implemented in the repository. A directory, placeholder, compile check, or planned design does not count as supported.

Support status:
- **Supported**: implemented and verified through the relevant build or runtime test.
- **Partial**: some implementation exists, but the platform is not ready for normal use.
- **Planned**: reserved for future implementation.
- **Not supported**: no usable implementation is currently provided.

## CPU architectures

| Architecture | AngOS name | Status | Notes |
|---|---|---|---|
| x86-64 | `x86-64` | Supported | Primary target. Kernel initialization is verified through both UEFI and Legacy BIOS QEMU boot tests. |
| IA-32 | `x86` | Supported | The 32-bit kernel foundation and separate IA-32 UEFI boot path are verified in QEMU through foundation and timer initialization. It does not yet have feature parity with x86-64. |
| x86-16 | `x86-16` | Partial | 16-bit BIOS boot stages exist, but there is no standalone 16-bit kernel. |

## Boot methods and firmware

| Boot method / firmware | Status | Notes |
|---|---|---|
| UEFI x86-64 | Supported | The x86-64 Tosaithe UEFI loader transfers control to the kernel. QEMU verifies physical memory, GDT, IDT, paging, heap, timer interrupts, and kernel initialization. |
| UEFI IA-32 | Supported | The IA-32 PE32 loader loads ELF32 segments, constructs initial paging and Tosaithe handoff data, exits boot services, and transfers control to the 32-bit kernel. QEMU verifies the x86 foundation and timer initialization. |
| Legacy BIOS / x86-64 | Supported | The AngOS-owned two-stage FAT32 loader loads the ELF64 kernel, builds the handoff and page tables, enters long mode, and transfers control to the kernel. QEMU verifies kernel initialization and timer interrupts. |
| Legacy BIOS / x86-16 | Partial | The real-mode stages provide firmware services for the x86-64 BIOS boot path; no standalone x86-16 kernel is implemented. |

## Filesystems

| Filesystem | Status | Notes |
|---|---|---|
| FAT16 | Supported | FAT16 test-disk and runtime test artifacts exist in the repository. |
| FAT32 | Supported | FAT32 test-disk and runtime test artifacts exist in the repository. |
| FAT12 | Not confirmed | Do not assume support until dedicated tests verify it. |
| Other filesystems | Not supported | No other filesystem should be considered supported without implementation and tests. |

## Naming and toolchain identifiers

AngOS source directories, build targets, and user-facing architecture names use `x86-64` and `x86`. The compiler target triples remain `x86_64-unknown-elf` and `i386-unknown-elf`; ELF machine constants and QEMU executable names retain their externally defined spellings. These are toolchain and format identifiers, not AngOS architecture names.

## Important distinctions

- CPU architecture support, firmware boot support, and filesystem support are separate capabilities. Supporting one does not imply support for every other combination.
- FAT support describes the filesystem implementation; it does not mean every firmware can boot from every FAT variant.
- IA-32 now has a QEMU-verified UEFI bootable kernel foundation, but it does not have feature parity with x86-64.
- x86-16 remains a partial target because no standalone 16-bit kernel is implemented.
- Status should be upgraded only when the corresponding build and runtime checks pass.
