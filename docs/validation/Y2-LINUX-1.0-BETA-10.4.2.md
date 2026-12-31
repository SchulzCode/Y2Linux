# Y2Linux 1.0 Beta 10.4.2: error reports that say more

Release `1.0.0-beta.10.4.2`, Y2Reborn `1.0.0-beta.10.4.2`, kernel `6.18.71-y2linux-1.0.0-beta.10.4.2`, update sequence 27300,
root `2026.08-platform-v1.388`. GitHub release `baseline-368` (build 368). Previous release:
[Beta 10.4.1](Y2-LINUX-1.0-BETA-10.4.1.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Restarts without a trace:** the player now keeps the system's messages up to the last moment. Until now they were empty after
  three of four unexpected restarts, so their cause could not be found.
- **Faults that never became a report** do now: programs and services that end badly, failed starts, breaks in the sound,
  Bluetooth and Wi-Fi. A report that can't be made at once is tried again.
- **Send Report Now** asks what went wrong and shows a short code for your issue on GitHub.
- **Mark a Problem** can be put on a button, to note the moment something goes wrong.
- **Weekly Summary** sends a few numbers once a week. It is off until you turn it on.
- Names of songs, headphones and networks stay out of reports, as before. See [error reports](../ERROR-REPORTS.md).

## How it was tested

- The platform gate, the platform's and Reborn's tests and the release image tests passed.
- The developer's player (ST7701S panel) was made to restart without warning by its hardware watchdog (build 367, which
  differs from the release only in which log files a report takes along). All messages up to the last line were there afterwards,
  36 KB of them; after a normal restart on the version before there were 100 bytes. About seven minutes later the player had
  sent a report about it by itself.
- It slept for 299 seconds without waking in between. Awake with the screen off it was as quiet as the version before (94 to
  102 interrupts a second; before, 88 to 102).
- Two reports sent by the player were searched for the names of its networks and Bluetooth devices: none was in them.
- The [standard test](../../tests/README.md) on the same player:

| Step | Result | What was seen |
| --- | --- | --- |
| Start | passed | 1.0.0-beta.10.4.2, every health check is well, no kernel warning |
| Play | passed | 8 s of a song, no gap, no error |
| Sleep and wake | passed | slept with the kernel suspended (1x), woke up, USB and charging are back |
| Update | passed | the last update is Acknowledged, looking for updates works |
| Restart | passed | back after 24 s; 1.0.0-beta.10.4.2, every health check is well, no kernel warning |

- **Not tested:** battery use over a night, breaks in the sound with a real Bluetooth headset, the new button command and the
  weekly summary on a player, a player with the GC9503V display panel, and Restore Previous System from this version.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays.

## Known issues

- With the screen off, the report about a crash can take about seven minutes after the start to be sent.
- A report is larger than before: about 0.9 MB instead of 0.6 MB on the developer's player.

Everything listed for [Beta 10.4.1](Y2-LINUX-1.0-BETA-10.4.1.md#known-issues) still applies.

## Technical appendix

- What is logged, where it is kept and the rules for new entries: [logging](../LOGGING.md).
- Kernel: the console log in memory takes every level; tasks stuck for two minutes and stuck work queues are named, without a
  restart; load figures (PSI) are available. Several drivers write changes only.
- The report receiver was updated before this release. It still takes the reports of older versions.
- No change to memory, partitions or the format of stored data.
- Images built from Linux `7a5c6eac`, Reborn `af7e967e`.
