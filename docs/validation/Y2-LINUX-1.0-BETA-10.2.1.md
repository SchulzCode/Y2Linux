# Y2Linux 1.0 Beta 10.2.1: fixes for reported problems

Release `1.0.0-beta.10.2.1`, Y2Reborn `1.0.0-beta.10.2.1`, kernel `6.18.71-y2linux-1.0.0-beta.10.2.1`, update sequence
26200, root `2026.08-platform-v1.379`. GitHub release `baseline-357` (build 357). Previous release:
[Beta 10.2](Y2-LINUX-1.0-BETA-10.2.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

| Report | What is better | Checked on the player |
| --- | --- | --- |
| [Reborn #298](https://github.com/SchulzCode/Y2Reborn/issues/298) | A song on the SD card can be deleted | Failed on 10.2 with the reported message, works now; the card is write-protected again afterwards |
| [Reborn #304](https://github.com/SchulzCode/Y2Reborn/issues/304) | Files Not Read lists every unread file, also after a quick scan | Two broken files stayed listed through quick scans, and came back after the list was removed and the player restarted |
| [Y2Linux #192](https://github.com/SchulzCode/Y2Linux/issues/192) | Long audiobooks scroll smoothly | A book of 1,200 files: 14.5 pictures a second on 10.2, 27.6 now (the recorder's limit is about 30) |
| [Y2Linux #215](https://github.com/SchulzCode/Y2Linux/issues/215) | A picture in the book's folder shows in lists and Cover Flow | Missing on 10.2, there now |
| [Reborn #369](https://github.com/SchulzCode/Y2Reborn/issues/369) | One series in several spellings is one series | Five test books made three entries on 10.2 and one now. Whether the reporter's books are tagged like this is not known |
| [Reborn #373](https://github.com/SchulzCode/Y2Reborn/issues/373) | Scrolling up in a skin's settings keeps the page still | Big Type, Settings |
| [Reborn #374](https://github.com/SchulzCode/Y2Reborn/issues/374) | Moving pictures in skins keep their speed while paused | 3.9 pictures a second paused on 10.2, 15.1 now |
| [Reborn #377](https://github.com/SchulzCode/Y2Reborn/issues/377) | Turning the screen on shows the current song at once | On 10.2 the old cover was lit first; in 3 of 3 tries the new one stands complete at the first light |
| [Reborn #378](https://github.com/SchulzCode/Y2Reborn/issues/378) | The charging screen no longer flickers | Its drawing, run on the running player: the old one was empty for a moment in every frame, the new one never. Not seen on a switched-off player |
| [Reborn #217](https://github.com/SchulzCode/Y2Reborn/issues/217) | This Player's Name is in Settings → System → About too | There with Bluetooth off |
| [Y2Linux #214](https://github.com/SchulzCode/Y2Linux/issues/214) | The percentage falls while the cable is in but nothing charges (fix by jonasevcik) | 99, 98, 97 in seven minutes with charging stopped |

Two more come from error reports, not from issues:

- **Display settings that did not arrive** (23 of about 900 reported starts): turning the screen off could then fail. The
  player now reads one of them back and sets the display again. Why they get lost is not known. It did not happen on the
  developer's player, so the repair itself has not been seen at work.
- **A freeze seconds after the start** on some players with the GC9503V display: a diagnostic readout that ran at that
  moment is gone. That it was the cause is likely, not proven.

## How it was tested

- The platform gate, all Reborn tests and the 601 release image tests passed.
- The checks in the table ran on the developer's player (ST7701S panel). #377 got a second change after the first round; #298,
  #374 and #377 were checked again after it.
- Also: FLAC at 96 kHz, MP3 and AAC with seeking and no sound gap, Bluetooth on and off, Wi-Fi, six times screen off and on,
  a deep sleep of 42 seconds with the cable in, three restarts.
- The published build 357 has the same player and system code as the tested build 356; only its number differs. It was
  installed as an update and checked briefly.
- **Not tested on a player:** a Bluetooth headset, sleep without the cable, battery use, the other display panel (GC9503V), the
  charging screen of a switched-off player, and Restore Previous System from this version.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays. **Restore Previous System** (Settings → System →
About, tap Version seven times, then Diagnostics) goes back to the version you had.

## Known issues

- Some players restart or switch off without leaving a trace, also on Beta 10.2. The cause is not known.
- Everything listed for [Beta 10.2](Y2-LINUX-1.0-BETA-10.2.md#known-issues) still applies.

## Technical appendix

- DSI patch 0017: the interrupt enable register is read back after a modeset; if it differs, the block is power-cycled and
  programmed again, three times at most. The scan sampler no longer dumps register blocks after an enable.
- Library: a new table `scan_folder_unread`, added without a schema change; older versions ignore it.
- No memory, partition or program interface change.
- Images built from Linux `1b272711`, Reborn `60af310e`.
