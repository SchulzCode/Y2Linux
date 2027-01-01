# Y2Linux 1.0 Beta 10.5.1: a video pauses when you leave it

Release `1.0.0-beta.10.5.1`, Y2Reborn `1.0.0-beta.10.5.1`, kernel `6.18.71-y2linux-1.0.0-beta.10.5.1`, update sequence 28800,
root `2026.08-platform-v1.403`. GitHub release `baseline-383` (build 383). Previous release:
[Beta 10.5](Y2-LINUX-1.0-BETA-10.5.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Back or Home pauses a video.** Before, its sound played on in the menus. Choose the video again and it goes on where you left it.
- Opening the video's menu or Up Next doesn't pause it, and with the screen switched off its sound plays on, as before.
- Music, podcasts and audiobooks keep playing while you look around, as before.

## How it was tested

- The platform gate, the platform's and Reborn's tests and the release image tests passed.
- On the developer's player (ST7701S display panel) the same test ran on Beta 10.5 and on this version: with Beta 10.5 the video
  played on after Back and after Home, with this version it paused and went on from the same place. Its menu, Up Next and the
  screen switched off left it playing, and a song played on after Back.
- Installed over the air on that player. Start, playing a song, sleep and wake, the update and a restart passed.
- **Not tested on a player:** videos over Bluetooth with this version, a night asleep, and players with the GC9503V display panel.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays.

## Known issues

- Everything listed for [Beta 10.5](Y2-LINUX-1.0-BETA-10.5.md#known-issues) still applies.

## Technical appendix

- Y2Reborn #430. Back only changed the page; the picture was no longer drawn, but nothing paused the sound.
- No change to the kernel, memory, partitions or the program interface.
- Images built from Linux `ed919e46`, Reborn `d1afddcd`.
