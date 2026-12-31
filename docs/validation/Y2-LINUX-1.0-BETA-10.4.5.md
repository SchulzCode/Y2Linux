# Y2Linux 1.0 Beta 10.4.5: a new Lyrics page

Release `1.0.0-beta.10.4.5`, Y2Reborn `1.0.0-beta.10.4.5`, kernel `6.18.71-y2linux-1.0.0-beta.10.4.5`, update sequence 27700,
root `2026.08-platform-v1.392`. GitHub release `baseline-372` (build 372). Previous release:
[Beta 10.4.4](Y2-LINUX-1.0-BETA-10.4.4.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Lyrics** looks like Now Playing: the colour of the cover, the line being sung in white across the whole width, and the
  song's time below.
- **Play from a line:** turn the wheel to pick a line and press **Select**. The music plays on while you look. **Back**, or five
  seconds without a button, returns to the line being sung.
- **Quicker to reach:** Lyrics is the second row when you press Select on Now Playing. You can also give a button the **Lyrics**
  command (Settings → Buttons & Wheel → Buttons).
- Three dots fill during a break in the singing, until the words return.
- When a song brings no lyrics, the page has a button that turns on **Find Lyrics Online**. It stays off until you choose it.

More: [lyrics](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/lyrics.md).

## How it was tested

- The platform gate, the platform's and Reborn's tests and the release image tests passed.
- This version was installed over the air on the developer's player (ST7701S display panel). Tried there with a real song: finding
  its lyrics online, following the music, picking a line and playing from it (also paused), Back, the five seconds, the break
  dots, the screen off and on, and the next song. The wheel and buttons were operated by software.
- Several skins were checked in pictures made on the computer.
- **Not tested on a player:** the wheel turned by hand, lyrics without times, the Lyrics button command, the page in other skins,
  a night asleep, battery use, real Bluetooth headphones, and players with the GC9503V display panel.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays.

## Known issues

Everything listed for [Beta 10.4.4](Y2-LINUX-1.0-BETA-10.4.4.md#known-issues) still applies.

## Technical appendix

- Only Reborn changed. While music plays the Lyrics page is drawn once a second for its time line.
- Going back to an older version: it doesn't know the Lyrics button command.
- No change to the kernel's code, memory, partitions or the format of stored data.
- Images built from Linux `2d37feeb`, Reborn `52df1b66`.
