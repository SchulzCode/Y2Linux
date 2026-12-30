# Internal Storage on every player: how the setup works

Built and released in Beta 7.9. The player turns the stock firmware's own storage into Internal Storage at its first
start. For owners: [Storage](../STORAGE.md). Today's layout and rules: [internal storage](../knowledge/internal-storage.md).
Code: `platform/crates/y2-platform/src/commands/storage/internal/`. Two things differ from the text below: the start screen
shows progress in words, and the player restarts after *Erase and Set Up*.

## Why

The 5.46 GiB partition p8 (the stock player's own storage) only becomes *Internal Storage* after
`y2-platform internal-media provision` over SSH. Public images carry no SSH key, so community players never get it: they
have the SD card and nothing else for music, and the radio firmware's Firmware drive sits on the small Y2DATA
(800 MiB, ≈585–770 MB free). An unpacked 860 MB `system.img` can never fit there (issue #39); the 518 MB file from the
Innioasis zip only just fits.

## Result: one layout on every player

| Partition | Name (label) | UUID | Size | Use |
| --- | --- | --- | --- | --- |
| p5 | `Y2ROOT` | `79324c69-6e75-4801-8000-000000000101` | 820 MiB | system (from the flashed image) |
| p7 | `Y2DATA` | `79324c69-6e75-4801-8000-000000000102` | 800 MiB | settings, logs, library database (from the flashed image) |
| p8 | `Y2MEDIA` | `79324c69-6e75-4801-8000-000000000103` | 5.46 GiB | *Internal Storage*, `/media/internal/music` |

Y2MEDIA is created with every ext4 setting named, so a later e2fsprogs cannot change it: `mkfs.ext4 -F -q -L Y2MEDIA
-U …0103 -m 0 -J size=64 -b 4096 -I 256 -i 16384 -O none,has_journal,ext_attr,resize_inode,dir_index,orphan_file,
filetype,extent,64bit,flex_bg,metadata_csum_seed,sparse_super,large_file,huge_file,dir_nlink,extra_isize,metadata_csum
-E lazy_itable_init=1,lazy_journal_init=1`. Checked on the host (e2fsprogs 1.47.4) against the owner's p8 (made
2026-10-10 by `provision`): identical features, 358 336 inodes, 1 432 576 blocks, no reserved blocks. The owner's player
already has this result; the setup never touches a valid Y2MEDIA.

## What the user sees

1. Flash with SP Flash Tool as today (same four rows; no new image, no partition-table change).
2. First start: the start screen shows **Setting up storage** for a few seconds; while kept files are copied the bar
   moves with the progress (up to a couple of minutes for 400 MB). Then Reborn starts.
3. Over USB: **Internal Storage** (5.4 GB), **SD Card** if inserted. While the radio firmware is missing, Internal
   Storage contains a folder **Firmware** with a README: copy `system.img` there (any size fits). The separate Firmware
   drive only appears on players without Internal Storage (case 3).
4. Reborn: *Wi-Fi and Bluetooth are ready*, the Firmware folder is removed; music goes to Internal Storage or SD.

Players already on Y2Linux: the same check at the first start **after** an update was confirmed (never during the
update's 180 s health boot); Settings → Storage shows *Restart to finish setting up Internal Storage* until then.

## The three cases (decided before anything is written)

The platform mounts the stock FAT **read-only** (after the #44 read-only check) and lists it:

| Case | Old storage holds | What happens |
| --- | --- | --- |
| 1 | nothing, or only stock leftovers | set up at once, no question |
| 2 | user files ≤ 400 MB, and Y2DATA keeps ≥ 150 MB free after a copy | files copied to Y2DATA (hash-checked), set up, files moved to *Internal Storage → Old Player Files* (hash-checked); the library finds old music at once |
| 3 | more, or the old storage cannot be read | nothing is changed; Reborn asks once (*Erase and Set Up* erases / *Later*); over USB the old files are shown **read-only** as *Old Storage* to copy off; Settings → Storage keeps *Set Up Internal Storage* |

**Stock leftovers** (never kept): empty folders; `.android_secure`, `Android/data/com.android.providers.media/albumthumbs`
(thumbnail cache), `.thumbnails` folders, `.nomedia`; computer clutter (`System Volume Information`, `.Spotlight-V100`,
`.Trashes`, `.fseventsd`, `.DS_Store`, `._*`). **Everything else counts as the user's**, including `LOST.DIR`, `Themes`
and app folders. Reference: the owner's stock p8 before conversion (backup 20261010/93) held 541 files, 31 MB — case 2.

Preconditions for any automatic run: p8 at the exact geometry (start 3742720, 11 460 608 sectors, internal controller)
with a vfat filesystem; battery ≥ 25 % or charging; no update waiting for its health check; USB file transfer not yet
running (the setup runs in `S02y2-media`, before USB and Reborn).

## Safety: every step can be interrupted

A record on **Y2DATA** (`/data/system/internal-media-setup.json`, survives formatting p8) names the partition (geometry,
old FAT serial) and the phase. Each boot resumes from it:

| Phase | Power lost here → next start |
| --- | --- |
| `staging` (case 2: copying to Y2DATA) | old FAT unchanged; copying resumes (verified copies are kept, partial `.part` files redone) |
| `formatting` | p8 may be unreadable; the record (same geometry + serial, all copies verified) is the only thing that allows formatting again |
| `migrating` (onto Y2MEDIA) | resumes with hashes; copies on Y2DATA are removed only after every file verified on Y2MEDIA |
| done | record removed; status says how many files were kept |

Without a matching record, an unreadable p8 is **never** formatted automatically (reported only). Copies use the
existing `copy_verified` (temporary name, fsync, SHA-256 of source and target, atomic rename). `/data/music` (old
unprovisioned library) is migrated as `provision` does today.

Build history: [the original plan](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/planning/INTERNAL-STORAGE-SETUP-PLAN.md).
