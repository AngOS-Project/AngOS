# AngOS Code Clarity Audit

## Purpose

Track clarity and consistency work separately from feature development. This audit is an initial repository-level review, not a claim that every source file has been exhaustively inspected.

## Initial observations

- The repository has distinct areas for architecture code, drivers, memory, filesystems, process management, libraries, and tests. Preserve this separation.
- The former `kernel/x86_64/entry.c` contained the complete interactive shell. It has been moved unchanged to `kernel/shell/shell.c`; the assembly entry path still calls the exported `kernel_main` symbol. Keep shell policy out of architecture-specific source directories.
- Filesystem code has uneven formatting density. `kernel/fs/FAT.c` contains long validation expressions and tightly packed operations that should be made easier to scan in focused edits.
- `kernel/fs/FS.c` uses different line-ending and formatting conventions from some neighbouring files. Normalise it only in a dedicated, reviewable formatting change.
- `kernel/fs/unused/` is explicitly marked as unused. Keep it separate from active implementations and verify references before considering removal.
- The root build file contains the active source list and many test targets. Keep build organisation understandable and avoid unrelated build-system changes during source cleanup.

## Work sequence

### Phase 1 — Establish conventions

- [x] Add repository-wide editor settings.
- [x] Add a formatter configuration for C-family source.
- [x] Document naming, formatting, function, comment, and validation expectations.
- [x] Link the guide from the contribution instructions.

### Phase 2 — Source organisation

- [x] Map the large x86_64 entry source to its actual responsibility.
- [x] Move the interactive shell source into `kernel/shell/` without changing its contents or exported entry symbol.
- [ ] Review filesystem module boundaries and public headers.
- [ ] Identify genuinely duplicated or unreachable implementations with reference checks.

### Phase 3 — Focused readability work

- [ ] Reformat selected files in small groups.
- [ ] Simplify long conditions and deeply nested control flow where safe.
- [ ] Extract helpers only where they improve the structure.
- [ ] Standardise naming in private implementation details without breaking public interfaces.

### Phase 4 — Validation

- [ ] Build the kernel and UEFI targets.
- [ ] Run the relevant native test targets.
- [ ] Review all changes for behavioural differences.
- [ ] Record remaining technical debt and checks that could not be run.

## Rules for this audit

- Do not delete backups, unused directories, or historical files merely because their names suggest they are obsolete.
- Do not change filesystem, boot, memory, or architecture behaviour as part of a formatting-only change.
- Do not perform a repository-wide automated rewrite.
- Keep each commit focused and easy to revert.
