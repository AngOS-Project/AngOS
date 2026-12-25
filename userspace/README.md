# Native applications

Build and validate native applications with `make test-userspace`.
Boot the explicit FAT32 test image with `make run-fat32`.

## Applications

| Executable | Purpose |
|---|---|
| `HELLO.ELF` | Basic application and package-install example |
| `ARGS.ELF` | Displays command-line arguments |
| `EXITCODE.ELF` | Tests process exit status |
| `INPUT.ELF` | Reads a line from the foreground keyboard |
| `FILES.ELF` | Lists, reads, copies, removes and creates filesystem entries |
| `PKG.ELF` | Implements the native package-management commands |

## Installing and running applications

The shell's `install` command copies a staged executable from `/vol/A/APPS/` into `/vol/A/`. The `run` command launches an installed executable.

```sh
install HELLO.ELF
run HELLO.ELF
```

## Package management

The official package-management command is `package`; `pk` is its short alias. Both commands run the package utility stored as `PKG.ELF`. Install that utility once before using either command: `install PKG.ELF`.

```sh
package install /vol/A/APPS/HELLO.PKG
pk list
package info HELLO
pk remove HELLO
```

Package manifests contain these fields:

```ini
name=HELLO
version=1.0
file=HELLO.ELF
depends=
```

Dependencies are comma-separated package names and must already be installed. Package names are limited to eight FAT-compatible characters. Metadata is stored in `/vol/A/PKG/`; installed executables are stored in `/vol/A/`.

The current package manager is local. It does not fetch packages, resolve version constraints, authenticate manifests or automatically install dependencies.
