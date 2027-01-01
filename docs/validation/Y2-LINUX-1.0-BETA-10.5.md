# Y2Linux 1.0 Beta 10.5: movies and shows from your own server

Release `1.0.0-beta.10.5`, Y2Reborn `1.0.0-beta.10.5`, kernel `6.18.71-y2linux-1.0.0-beta.10.5`, update sequence 28700,
root `2026.08-platform-v1.402`. GitHub release `baseline-382` (build 382). Previous release:
[Beta 10.4.10](Y2-LINUX-1.0-BETA-10.4.10.md). Builds 380 and 381 were test builds of this version.

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Apps can save videos,** if you allow it. They go into a folder of their own, and the app can't see your other videos.
- **Media Sync 3** uses this: choose movies, or the next unwatched episodes of a show, from your Jellyfin server. The server converts
  what the player can't show.
- **A small cloud** marks songs, videos, albums and playlists that an app keeps on the player, in every skin. Song Info names the app.
- **Long converted films open.** Reborn refused one of two hours before. Such films already on your card appear after the update.

## How it was tested

- The platform gate, the platform's and Reborn's tests and the release image tests passed.
- Installed over the air on the developer's player (ST7701S display panel), then restarted; the player's own checks passed.
- With a test Jellyfin server: two films and three episodes were synced to the SD card, then a film of two hours (360 MB, converted by
  the server) in about 75 seconds with the screen off. The connection was the USB cable, not Wi-Fi.
- The cloud was seen on a song and on videos.
- The film of two hours starts in about a second and plays on after jumps across its whole length. Subtitles are shown.
- Watched episodes being replaced by the next ones, and a conversion that breaks off, were tried in the simulator.
- **Not tested on a player:** a long film over Wi-Fi, battery use of a sync, pulling the SD card during a sync, a
  night asleep, and players with the GC9503V display panel.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays.

## Known issues

- What you watch on the player is not reported to your server. Mark episodes as watched there to get the next ones.
- Everything listed for [Beta 10.4.10](Y2-LINUX-1.0-BETA-10.4.10.md#known-issues) still applies.

## Technical appendix

- Program interface 6: the permission `video`, the folder `App Videos/<id>`, and the battery level for apps
  ([sync apps](../developer/SYNC-APPS.md)).
- Opening a file may read 32 MB. For MP4 a quarter of the file's size is added: a film in pieces has no index of them all, and each
  piece's header is read (45 MB for two hours).
- The library looks through every folder once after the update, so files it refused before are tried again.
- No change to the kernel, memory or partitions.
- Images built from Linux `68584f9b`, Reborn `f83d9514`.
