# AngOS Filesystem Phase 2

## Integrity checking

The integrity checker is read-only. It follows directory entries and file cluster chains, records referenced clusters, counts free and allocated clusters, reports lost clusters, detects cross-linked chains, validates chain lengths, identifies invalid allocation entries, and compares mirrored FAT copies when mirroring is enabled.

Include `FATCheck.h` and call `fat_check_volume(volume, &report)` with a mounted volume index.

The result is `FAT_CHECK_CLEAN` when no issues are found, `FAT_CHECK_ISSUES` when the report contains detected problems, or a negative result when the operation cannot complete. The report includes cluster totals, file and directory counts, invalid chains, cross-links, FAT mirror mismatches, lost clusters, bad clusters, reserved entries, and invalid directory or allocation entries.

The checker needs a cluster ownership bitmap. It currently refuses volumes that require more than 16 MiB for that bitmap rather than attempting an unbounded allocation.

## Lost-cluster repair

Lost clusters are allocated clusters that are not referenced by any reachable file or directory. They may contain recoverable data. Repair does not attempt file recovery.

Call `fat_repair_lost_clusters(volume, FAT_REPAIR_CONFIRMATION, &report)` only after reviewing the integrity report and deciding that unreferenced cluster data can be discarded.

Repair refuses to proceed when invalid chains, cross-links, invalid entries, or FAT mirror mismatches are present. When permitted, it marks lost clusters free, refreshes FAT32 FSInfo values when an FSInfo sector is available, flushes disk caches, and invalidates affected filesystem caches. A disk failure during repair can leave a partially repaired volume; make a backup before using it.

## Formatting

Formatting is destructive and erases the existing filesystem contents in the selected primary partition. It requires the explicit `FAT_FORMAT_CONFIRMATION` value and refuses partitions with open file or directory handles.

Build a `fat_format_options` value with the desired `fat_bits`, optional `sectors_per_cluster`, a label of up to eleven supported characters, and the confirmation value. Call `fat_format_partition(disk, partition, &options)` with a partition discovered by the volume manager.

A zero cluster-size setting selects a suitable power-of-two cluster size automatically. The formatter supports the AngOS FAT8 format and FAT12, FAT16, and FAT32 layouts. FAT8 is AngOS-specific and is not intended to be interoperable with standard FAT utilities. The formatter rejects partition sizes that cannot represent the requested FAT variant.

After a successful format, call `volume_mount_partition(disk, partition, &volume_index)` to assign a drive letter.

## Tests

Run `make test-fat-phase2` for formatter, mount, integrity, mirrored-table, cross-link, and lost-cluster repair tests. The existing FAT and ATA test targets remain separate and should also be run.
