# Native applications

Build and validate: make test-userspace
Boot the explicit FAT32 image: make run-fat32

Install staged applications with install HELLO.ELF, then run HELLO.ELF.
For the package-manager example, start with HELLO.ELF not installed.
The examples are HELLO.ELF, ARGS.ELF, EXITCODE.ELF, INPUT.ELF,
FILES.ELF and PKG.ELF.

FILES.ELF supports list, cat, copy, remove, mkdir and rmdir.
PKG.ELF supports install, remove, list and info.

Example: run PKG.ELF install /vol/A/APPS/HELLO.PKG

Manifest fields are name, version, file and depends. Dependencies are
comma-separated package names and must already be installed. Package names
are limited to eight FAT-compatible characters. Metadata is stored in
/vol/A/PKG and executables in /vol/A.

The package manager does not fetch packages, resolve version constraints,
authenticate manifests or automatically install dependencies.
