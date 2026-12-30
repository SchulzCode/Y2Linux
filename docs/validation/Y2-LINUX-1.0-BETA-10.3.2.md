# Y2Linux 1.0 Beta 10.3.2: a fix for copying folders from a computer

Release `1.0.0-beta.10.3.2`, Y2Reborn `1.0.0-beta.10.3.2`, kernel `6.18.71-y2linux-1.0.0-beta.10.3.2`, update sequence
26600, root `2026.08-platform-v1.383`. GitHub release `baseline-361` (build 361). Previous release:
[Beta 10.3.1](Y2-LINUX-1.0-BETA-10.3.1.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- Fixed: since Beta 10.2 the player refused to open empty folders for a computer connected by USB, on Internal Storage and on
  the SD card. Copying a skin or another folder from Windows could fail because of that
  ([Y2Reborn #388](https://github.com/SchulzCode/Y2Reborn/issues/388)).

## How it was tested

- The platform gate, the platform's and Reborn's tests and the 601 release image tests passed. A new test lists an empty
  folder; it fails without the fix.
- On the developer's player (ST7701S panel), connected to a Linux computer by USB: Beta 10.3.1 refused every empty folder on
  both storages. With build 361 the same test opened all of them, copied folders and files into them and deleted them again.
- Build 361 was installed there as an update and passed the [standard test](../../tests/README.md):

| Step | Result | What was seen |
| --- | --- | --- |
| Start | passed | 1.0.0-beta.10.3.2, every health check is well, no kernel warning |
| Play | passed | 8 s of a song, no gap, no error |
| Sleep and wake | passed | slept with the kernel suspended (1x), woke up, USB and charging are back |
| Update | passed | the last update is Acknowledged, looking for updates works |
| Restart | passed | back after 26 s; every health check is well, no kernel warning |

- **Not tested:** copying from a Windows computer. Also not tried on a player: a Bluetooth headset, sleep without the cable,
  battery use, the other display panel (GC9503V) and Restore Previous System from this version.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays. **Restore Previous System** (Settings → System →
About, tap Version seven times, then Diagnostics) goes back to the version you had.

## Known issues

Everything listed for [Beta 10.3](Y2-LINUX-1.0-BETA-10.3.md#known-issues) still applies.

## Technical appendix

- Since the port to uMTP-Responder 2.0.0 our patch 0001 skipped `.` and `..` when it opened a folder. With nothing else in it
  the folder counted as unreadable and GetObjectHandles answered AccessDenied.
- No change to the kernel (only its name), memory, partitions or stored data. Reborn changed only its version.
- Images built from Linux `86d86916`, Reborn `af95f6c3`.
