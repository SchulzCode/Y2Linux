# Y2Linux 1.0 Beta 9.3.55: hidden folders stay out of the library

Release `1.0.0-beta.9.3.55`, Y2Reborn `1.0.0-beta.9.3.55`, kernel `6.18.56-y2linux-1.0.0-beta.9.3.55`, update
sequence 21300, root `2026.08-platform-v1.331`. GitHub release `baseline-308` (build 308). Previous release:
[Beta 9.3.54](Y2-LINUX-1.0-BETA-9.3.54.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In one paragraph

Computers leave hidden folders on memory cards: a Linux file manager keeps deleted files in `.Trash-1000`, macOS
and Windows keep their own. The player only knew a few of the macOS ones, so songs in the others, such as songs you
had deleted on a Linux computer, showed up in the library. The library now leaves every hidden folder and hidden
file out, like the playlists already did.

## What changed

- **Hidden folders and files stay out** ([Y2Reborn #258](https://github.com/SchulzCode/Y2Reborn/issues/258)): a
  folder or file whose name starts with a dot and a letter (`.Trash-1000`, `.Trashes`, `.Spotlight-V100`,
  `.stversions`) is hidden and isn't scanned, and neither are `System Volume Information`, `$RECYCLE.BIN`,
  `LOST.DIR` and `lost+found`. Songs that came from such a folder leave the library at the next scan.
- Album folders that only start with dots or a dot and a number, such as "...And Justice for All" or
  ".5: The Gray Chapter", are music and stay in the library.

## How it was tested

- **Tests**: the platform gate and the release image tests passed. A new scan test puts a song in `.Trash-1000`,
  a hidden song next to an album and an album folder named "...And Justice for All": only the hidden ones stay out,
  also on the quick scan after it. On the old code the song in `.Trash-1000` is in the library.
- **On a player**: the release image is installed on the developer's player (update Acknowledged, Reborn started).
  A copy of a song in a new `.Trash-1000` folder and a copy in a normal folder on Internal Storage, then a scan: the
  library grew by one song, the normal one. Both folders were removed again and the next scan went back to the
  count before.

## Updating

Settings → System → Software Update → **Update Now**. Your music, playlists, settings, Wi-Fi networks and Bluetooth
pairings stay. **Restore Previous System** (Settings → System → About, tap Version seven times, then Diagnostics) goes
back to the version you had.

## Known issues

- Everything listed for [Beta 9.3.54](Y2-LINUX-1.0-BETA-9.3.54.md#known-issues) still applies.

## Technical appendix

- Cause: `reborn_library::system_folder` matched only `.Spotlight-V100`, `.fseventsd`, `.Trashes` and
  `.TemporaryItems`, while `playlists::skipped` already left out every dot folder.
- Fix: `reborn_platform::playlists::hidden` (a dot, then an ASCII letter or `_`) and `hidden_or_system` (plus the
  four system folder names) are shared by the scan's folder walk, `files::supported` (hidden files) and the playlists;
  a quick scan's recorded child folders are filtered by the same rule. Reborn `31937f0`.
- Images built from Linux `28f42be6`, Reborn `3f735e5`.
