# AngOS Code Style

This guide defines the baseline conventions for new and modified AngOS code. It is intended to make the codebase predictable without forcing large, risky rewrites.

## Scope

Apply these rules to new code and to code that is already being changed for a functional reason. Existing files should be reformatted in focused, reviewable groups. Do not reformat the entire repository in one change.

## Formatting

- Use UTF-8 text and LF line endings.
- Use four spaces for indentation in C and header files.
- Use tabs for Makefiles, as required by make.
- Keep a final newline in text files.
- Use the repository's `.editorconfig` and `.clang-format` settings as the formatting baseline.
- Keep lines readable. Prefer splitting long conditions and argument lists across multiple lines.
- Keep braces and indentation consistent within each language.

## Naming

- Use lower_snake_case for C functions and local variables.
- Use descriptive names that explain a value's role.
- Use UPPER_SNAKE_CASE for macros and compile-time constants.
- Preserve established public names and interfaces unless a deliberate API change is part of the work.
- Avoid cryptic abbreviations except for established hardware and format terminology.

## Functions and files

- Give each source file one clear primary responsibility.
- Keep functions focused on one operation or a closely related sequence.
- Extract helpers when they clarify a meaningful operation, not merely to reduce line count.
- Keep private helpers `static`.
- Put declarations needed by multiple source files in the appropriate header.
- Avoid exposing internal implementation details through public headers.

## Comments and documentation

- Prefer clear names and straightforward control flow over explanatory comments.
- Add comments when they explain a non-obvious constraint, invariant, hardware requirement, or reason for a decision.
- Do not add comments that merely repeat the code.
- Update relevant help text and documentation when commands, interfaces, or behaviour change.

## Error handling

- Check inputs and resource acquisition before using them.
- Keep failure paths explicit and release resources consistently.
- Preserve the distinction between expected conditions and actual errors.
- Do not silently ignore failures from operations whose result matters.

## Refactoring and compatibility

- Do not combine readability changes with unrelated feature work.
- Preserve behaviour unless a bug fix is explicitly intended.
- Avoid broad renames of public symbols and command interfaces during formatting work.
- Remove code only after confirming that it is unused and not part of a planned or externally used interface.
- Prefer small commits that can be reviewed and tested independently.

## Validation

For each focused change:

1. Review the diff for accidental behaviour changes.
2. Build the affected target when the required toolchain is available.
3. Run the relevant native tests.
4. Record any checks that could not be run.

Formatting tools do not replace compilation or tests.
