# Partition layout

Y2Linux keeps the stock partition tables and loaders and reuses five stock partitions. The same table as data, with every
address space: [production-partitions.json](production-partitions.json). Starts below are bytes on the stock logical disk;
eMMC commands add `0xb80000`, scatter files add `0x1400000`
([why](../knowledge/storage06-addressing-correction.md)).

| Stock name | Start | Size | Use |
| --- | --- | --- | --- |
| PRELOADER | `0x0` | `0x1400000` | Stock, never written: Boot ROM handoff; special hardware region span unresolved |
| MBR | `0x0` | `0x80000` | Stock, never written: Stock partition table |
| EBR1 | `0x80000` | `0x80000` | Stock, never written: Stock extended partition table |
| PRO_INFO | `0x100000` | `0x300000` | Stock, never written: Device/product identity; exact contents private/unknown |
| NVRAM | `0x400000` | `0x500000` | Stock, never written: Device-specific calibration and identity |
| PROTECT_F | `0x900000` | `0xa00000` | Stock, never written: Protected device data |
| PROTECT_S | `0x1300000` | `0xa00000` | Stock, never written: Protected device data |
| SECCFG | `0x1d00000` | `0x20000` | Stock, never written: Security configuration |
| UBOOT | `0x1d20000` | `0x60000` | Stock, never written: Stock LK bootloader |
| BOOTIMG | `0x1d80000` | `0x1000000` | Y2Linux: Kernel, device tree, rescue |
| RECOVERY | `0x2d80000` | `0x1000000` | Y2Linux: Y2 recovery image |
| SEC_RO | `0x3d80000` | `0x600000` | Stock, never written: Security/radio configuration |
| MISC | `0x4380000` | `0x80000` | Y2Linux: Start request for the recovery image, first 4 KiB only |
| LOGO | `0x4400000` | `0x300000` | Stock, never written: LK display resource |
| EBR2 | `0x4700000` | `0x80000` | Stock, never written: Stock extended partition table |
| EXPDB | `0x4780000` | `0xa00000` | Stock, never written: Legacy crash records; no reclamation without dependency review |
| ANDROID | `0x5180000` | `0x33400000` | Y2Linux: `Y2ROOT`, the system |
| CACHE | `0x38580000` | `0x7e00000` | Stock, never written: Unused Android cache; potential later staging, left untouched |
| USRDATA | `0x40380000` | `0x32000000` | Y2Linux: `Y2DATA`, `/data` |
| FAT | `0x72380000` | `0x15dc00000` | Y2Linux: `Y2MEDIA`, `/media/internal`; runs to the end of the disk |
| BMTPOOL | `0xffff00a8` | `0x1500000` | Stock, never written: Vendor sentinel/unaligned special region: DO NOT TOUCH |

## Rules

- The kernel allows writes to the partitions in use and nothing else ([storage-policy.h](../../kernel/platform/storage-policy.h)).
  The system started from `BOOTIMG` can't write `BOOTIMG`; the one started from `RECOVERY` can't write `RECOVERY`
  ([why](platform-ota-v2.md#why-a-recovery-image)).
- Partitions are accepted by controller, disk size, start and length, never by label or device number alone.
- The supported disk is 7,784,103,936 bytes (15,203,328 sectors). Other sizes are refused.
- Images for SP Flash Tool are raw ext4: the loader in use rejects sparse images.
- Only a first installation creates `Y2DATA`. `FAT` becomes `Y2MEDIA` at the first start
  ([internal storage](../knowledge/internal-storage.md)).
