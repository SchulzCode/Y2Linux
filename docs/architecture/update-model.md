# Update model

A player has one system and one installer, each able to replace the other. There are no A/B system partitions.

| Unit | Partition | Replaced by an update |
| --- | --- | --- |
| Kernel, device tree, rescue and the matching kernel modules | `BOOTIMG` | yes |
| System with Reborn (`Y2ROOT`, ext4) | `ANDROID` | yes |
| Y2 recovery image, the installer | `RECOVERY` | when it changed |
| Settings, library, apps, pairings, SSH keys (`Y2DATA`, ext4, `/data`) | `USRDATA` | never |
| Music (`Y2MEDIA`, ext4, `/media/internal`) | `FAT` | never |

- An update is one signed package with a sequence number that must rise. The running system downloads and checks it, the
  recovery image writes it. A new system that doesn't report healthy is replaced by the one before.
- `/data` must stay readable by the release before: fields may be added, never renamed, removed or retyped without a
  migration the older release tolerates. `tools/development/record-compat.py` checks this in the platform gate.
- Modules belong to `BOOTIMG`; the rescue stages them in `/run/y2/modules` and binds them at `/lib/modules`.
- The system partition is writable, but hand edits outside `/data` are lost at the next update.
- Loaders, partition tables, NVRAM, protected and security partitions are never written.

How it works: [over-the-air updates](platform-ota-v2.md), [signatures, index and rollback](platform-update-v1.md),
[for owners](../RECOVERY-AND-UPDATES.md). Partitions: [layout](production-storage-v1.md).
