# Y2Linux 1.0 Beta 10.1: apps can bring music onto the player

Release `1.0.0-beta.10.1`, Y2Reborn `1.0.0-beta.10.1`, kernel `6.18.56-y2linux-1.0.0-beta.10.1`, update sequence 25800,
root `2026.08-platform-v1.374`. GitHub release `baseline-353` (build 353). Previous release:
[Beta 10](Y2-LINUX-1.0-BETA-10.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Apps can add music**, when you allow it: into a folder of their own, `App Music`, on Internal Storage or on the SD card,
  whichever you choose. They can add, replace and delete songs there and nowhere else.
- When you leave the app, the songs are in your library, with covers and playlists. They stay when you remove the app.
- **There is no sync app in the store yet.** This release makes them possible; [Sync apps](../developer/SYNC-APPS.md) is the
  guide for makers, with a whole example for Navidrome and other Subsonic servers.

## How it was tested

- The platform gate, the Reborn tests, the SDK tests and the release image tests passed.
- On the developer's player, with the example app: 300 MB onto the SD card in about 12 s and onto Internal Storage in about
  10 s; ten songs (45 MB) from a public Navidrome server over Wi-Fi at about 3 MB/s, most of them with the screen off.
- App left, app ended and connection cut in the middle of a song: nothing half stayed, and the card was closed again.
- Internal Storage full: the app said so, and nothing half stayed.
- New, changed and removed songs, and a playlist with its cover, were right in the library after leaving the app.
- With the release build itself (353), installed over the air: Wi-Fi gone for some seconds in the middle of a song, and the
  sync went on by itself; its ten songs were in the library; Pinwork, an app made before this release, still opens.
- **Not tested on a player:** pulling the SD card during a sync, a full SD card, and what a long sync takes from the battery.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays. **Restore Previous System** (Settings → System →
About, tap Version seven times, then Diagnostics) goes back to the version you had.

## Known issues

- Syncing works while the app is open, also with the screen off; your music stops meanwhile.
- Everything listed for [Beta 10](Y2-LINUX-1.0-BETA-10.md#known-issues) still applies.

## Technical appendix

- Program interface 3: permission `music`. The session daemon writes the files and renames whole ones into place; new holder
  `app` of the SD card's write window. Programs of interface 2 are unchanged. Older players refuse an app with interface 3
  with "needs a newer Y2Linux". Protocol: [PROGRAMS.md](../developer/PROGRAMS.md).
- SDK: `y2_music_*`, `y2_choose_storage`, `y2json.h`; the simulator has storages and `--card`.
- No kernel, memory, partition or `/data` schema change.
- Images built from Linux `136305ea`, Reborn `ede93e0b`.
