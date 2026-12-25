# AngOS Code Clarity Audit

## Purpose

Track clarity and consistency work separately from feature development. This audit is an initial repository-level review, not a claim that every source file has been exhaustively inspected.

## Initial observations

- The repository has distinct areas for architecture code, drivers, memory, filesystems, process management, libraries, and tests. Preserve this separation.
- `kernel/x86_64/entry.c` still contains the interactive shell and architecture entry path. A move into `kernel/shell/` was explored on the code-clarity branch, but is deferred here because `main` has since added kernel-entry functionality. Keep the current entry implementation intact; extract the shell only in a separate change that preserves and tests the newer entry path.
- The FAT implementation is layered across `FATCore.c` (volume geometry and cluster/FAT operations), `FATNode.c` (directory entries, lookup, and reads), `FATWrite.c` (mutations), `FATCheck.c` (validation/repair), and `FATFormat.c` (formatting). `FAT.c` remains a separate compatibility layer with older FAT16/FAT32 APIs and shell-facing FAT16 listing/file-display functions. Do not merge or delete it until those interfaces have been migrated and their callers verified.
- `FS.c` is the filesystem API facade. Its file operations use `FATNode`/`FATWrite`, and directory enumeration uses the native `fat_node_dir` iterator. The unreachable legacy directory fallbacks have been removed from the facade. The public `FAT.h` still exposes legacy structures and functions, so those are interfaces to account for, not automatically dead code.
- `FAT.c` contains long validation expressions and repeated low-level FAT handling. Refactor only after each function's dependencies and callers are mapped; avoid extracting helpers based only on similar-looking code.
- `kernel/fs/FS.c` uses different line-ending and formatting conventions from some neighbouring files. Normalise it only in a dedicated, reviewable formatting change.
- `kernel/fs/unused/` is explicitly marked as unused. Keep it separate from active implementations and verify references before considering removal.
- The root build file contains the active source list and many test targets. Keep build organisation understandable and avoid unrelated build-system changes during source cleanup.


## FAT compatibility caller audit

The in-tree caller review confirms that the active filesystem API and the older compatibility layer are not equally used:

- `fat_detect()` is still used by the shell's FAT inspection commands. `fat_list_root()` and `fat_cat()` are also still used by the shell, so these diagnostic commands must be preserved unless the shell commands are deliberately migrated.
- `fat_setup()` and `fat_probe()` have no in-tree production callers in the current branch. Volume discovery and mounting use `volume_manager_scan()`, `volume_mount_partition()`, and `fat_native_mount()` instead.
- `FS.c` opens and reads files through `FATNode` and `FATWrite`; it does not call the old `fat_read()`, `fat16_read()`, or `fat_filesize()` entry points. Those read helpers and their lookup helpers are retained in `FAT.c`, but no in-tree production caller reaches them.
- `opendir()` always creates a `fat_node_dir` iterator and marks the directory state as native. The older FAT16/FAT32 branches in `readdir()` and `closedir()` had no creation path through the current public filesystem API. Those unreachable branches have now been removed from `FS.c`; the legacy functions remain available in `FAT.c` for compatibility. The old `fat16_dir_open()` and `fat32_dir_open()` functions have no in-tree production callers.

This audit identifies candidates for a later compatibility cleanup; it does not remove public declarations or implementations. Preserve the shell diagnostics and avoid deleting compatibility entry points until their intended external compatibility status is decided.

## Work sequence

### Phase 1 — Establish conventions

- [x] Add repository-wide editor settings.
- [x] Add a formatter configuration for C-family source.
- [x] Document naming, formatting, function, comment, and validation expectations.
- [x] Link the guide from the contribution instructions.

### Phase 2 — Source organisation

- [x] Map the large x86_64 entry source to its actual responsibility.
- [ ] Move the interactive shell into `kernel/shell/` after separating it safely from the newer kernel-entry functionality on `main`.
- [x] Map the FAT core, node, write, check, format, compatibility, and filesystem-facade responsibilities.
- [x] Review `FAT.h` as a public compatibility surface and normalize its indentation to the repository's four-space convention.
- [x] Audit in-tree callers of the legacy FAT entry points and document active, internal-only, and dormant compatibility paths.

### Phase 3 — Focused readability work

- [x] Normalize the public `FAT.h` header indentation and reflow selected long validation conditions in `FAT.c` and `FS.c` without changing their expressions or the existing `FS.c` line-ending convention.
- [x] Remove the unreachable FAT16/FAT32 directory fallback from the active filesystem facade; keep the compatibility implementation isolated.
- [x] Extract helpers only where they improve the structure.
- [ ] Standardise naming in private implementation details without breaking public interfaces.

### Phase 4 — Validation

- [x] Build the kernel and UEFI targets. The kernel build compiles the legacy `FAT.c` compatibility layer; the UEFI build uses Clang's Windows COFF target for the `lld-link` PE/COFF linker.
- [x] Run the relevant native test targets through the filesystem and kernel CI workflows.
- [x] Review the focused changes for behavioural differences.
- [x] Record remaining technical debt and checks that could not be run.

Validation notes:

- The filesystem CI workflow passed the block, VFS, volume, FAT core, FAT node, filesystem API, FAT write, ATA flush, and FAT phase 2 tests, followed by the kernel and UEFI builds.
- The kernel CI workflow passed the memory, heap, scheduler, task, ELF64, syscall, process, and filesystem tests, followed by the kernel build.
- The legacy compatibility functions in `FAT.c` are compile-checked but do not have a dedicated native runtime test target. Their runtime behaviour remains unverified by this validation pass.
- No QEMU or physical-machine boot smoke test was run.

## Rules for this audit

- Do not delete backups, unused directories, or historical files merely because their names suggest they are obsolete.
- Do not change filesystem, boot, memory, or architecture behaviour as part of a formatting-only change.
- Do not perform a repository-wide automated rewrite.
- Keep each commit focused and easy to revert.

### Remaining FAT compatibility cleanup map

The focused review of `FAT.c` found several repeated responsibilities worth addressing in isolated changes:

- FAT32 cluster geometry was independently validated in `fat32_next_cluster()`, `fat_read()`, `find_fat_entry()`, `fat32_dir_open()`, and `fat32_dir_read()`. These paths now share the private `fat32_cluster_geometry()` check; caller-specific root-cluster checks, state checks, and diagnostics remain at the call sites.
- FAT32 short-name formatting and long-filename sequence handling already have private helpers used by directory lookup and enumeration. `find_fat_entry()` now reuses the shared short-name formatter; its separate long-filename sequence parser remains unchanged because the existing paths enforce different metadata checks.
- FAT16 volume geometry is parsed separately by the legacy file lookup, file display, listing, and write paths. These paths do not all impose identical bounds or return conventions, so they should not be collapsed into one parser until their compatibility requirements are explicit.
- The FAT16 file lookup, root listing, and shell file-display paths now share the MBR partition-start and boot-sector read step. Their subsequent BPB validation remains separate because the callers have different requirements.
- FAT16 8.3 short-name formatting is now shared by the root listing and filename comparison paths. Their case handling remains in the comparison function, keeping display names unchanged.
- `fat_setup()` first mounts through `fat_native_mount()` and then reparses FAT32 boot metadata into the older `fat_fs_info` representation. It has no in-tree production caller; retain it until external compatibility is decided.
- `fat_detect()` remains used by shell diagnostics. `fat_probe()` is only a wrapper around it and currently has no in-tree production caller.

Treat this list as a sequence of small refactors, not a mandate to remove compatibility APIs. For each change, preserve public declarations, document any remaining duplicate path, and keep behavioural changes separate from readability-only edits.
