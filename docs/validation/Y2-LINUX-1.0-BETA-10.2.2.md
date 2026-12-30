# Y2Linux 1.0 Beta 10.2.2: clearer texts on the player

Release `1.0.0-beta.10.2.2`, Y2Reborn `1.0.0-beta.10.2.2`, kernel `6.18.71-y2linux-1.0.0-beta.10.2.2`, update sequence
26300, root `2026.08-platform-v1.380`. GitHub release `baseline-358` (build 358). Previous release:
[Beta 10.2.1](Y2-LINUX-1.0-BETA-10.2.1.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

The English texts of the player are rewritten ([Reborn #381](https://github.com/SchulzCode/Y2Reborn/pull/381),
[Y2Linux #218](https://github.com/SchulzCode/Y2Linux/pull/218)): settings and their explanations, questions, messages, errors,
the Wi-Fi Share page and the screens during an update. They are shorter, say what is lost before something is deleted, and
name the right place in Settings. How texts are written from now on: [English text on the Y2](../developer/UI-WRITING.md).

Some names changed:

| Before | Now | Where |
| --- | --- | --- |
| Files Not Read | Unreadable Files | Settings → Music & Storage |
| SD Card as a USB Stick | Use SD card as a USB drive | Settings → Music & Storage → Storage |
| Set Up Now | Erase and Set Up | The question about the old Internal Storage |

Nothing else on the player works differently.

## How it was tested

- The platform gate, all Reborn tests and the 601 release image tests passed.
- All 309 preview screens were drawn; the 30 with the longest texts were looked at: nothing is cut off.
- Build 358 was installed as an update on the developer's player (ST7701S panel) and passed the
  [standard test](../../tests/README.md):

| Step | Result | What was seen |
| --- | --- | --- |
| Start | passed | 1.0.0-beta.10.2.2, every health check is well, no kernel warning |
| Play | passed | 8 s of a song, no gap, no error |
| Sleep and wake | passed | slept with the kernel suspended (1x), woke up, USB and charging are back |
| Update | passed | the last update is Acknowledged, looking for updates works |
| Restart | passed | back after 26 s; every health check is well, no kernel warning |

- **Not tested on a player:** the new texts one by one, a Bluetooth headset, sleep without the cable, battery use, the other
  display panel (GC9503V) and Restore Previous System from this version.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays. **Restore Previous System** (Settings → System →
About, tap Version seven times, then Diagnostics) goes back to the version you had.

## Known issues

Everything listed for [Beta 10.2.1](Y2-LINUX-1.0-BETA-10.2.1.md#known-issues) still applies.

## Technical appendix

- No change to the kernel, memory, partitions, the program interface or stored data. The kernel differs only in its name.
- The recovery image has the new texts, too.
- In the repository only: a faster gate, tool tests on GitHub and more automatic checks ([tests](../../tests/README.md)); the SDK
  examples (Music Sync, News, Reader) have new texts.
- Images built from Linux `8b0b579e`, Reborn `a4a3d24e`.
