# Y2Linux 1.0 Beta 10.4.6: one rule for covers

Release `1.0.0-beta.10.4.6`, Y2Reborn `1.0.0-beta.10.4.6`, kernel `6.18.71-y2linux-1.0.0-beta.10.4.6`, update sequence 28000,
root `2026.08-platform-v1.395`. GitHub release `baseline-375` (build 375). Previous release:
[Beta 10.4.5](Y2-LINUX-1.0-BETA-10.4.5.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Covers work the same way** for music, audiobooks, podcasts and videos, and in every place: lists, Cover Flow, Home and Now
  Playing.
- **Music and audiobooks:** the picture in the folder comes first, then one named like the file, then the one inside the file. A song
  without any shows the one from another song of its album; an audiobook part the one from another part.
- **Videos, podcast episodes and folders with several albums:** a picture named like the file comes first (`Film.jpg` beside
  `Film.mp4`), then the one inside, then the folder's. A video without any shows a frame of itself.
- **`CD1`, `Season 2`:** the cover in the folder above is used when the folder itself has none.
- **No cover:** a note, a book, a microphone or a film says what it is, also in Cover Flow.
- **Very large covers** and covers saved as another picture type than they are now show.
- **Home and Now Playing:** the cover, the title and the progress bar move to their new places when you go from one to the other.

The sign in Cover Flow (Y2Reborn #391) and the move between Home and Now Playing (Y2Reborn #409) are by @jonasevcik.

## How it was tested

- The platform gate, the platform's and Reborn's tests and the release image tests passed.
- Installed over the air on the developer's player (ST7701S display panel). Twelve test files were tried in Now Playing: a cover
  from another song, above `CD1`, 6000 x 6000 pixels, progressive JPEG, large PNG, a wrong type label, two episodes of a show, an
  audiobook and files without a cover. The lists of shows, episodes, books, authors and videos were looked at too. That was done
  with the two test builds before this one; the cover code is the same.
- Home to Now Playing and back, ten times paused and ten times with music, on this build: no missed frame, no gap in the music.
- The buttons were operated by software.
- **Not tested on a player:** covers in other skins and in the album grid, a night asleep, battery use, real Bluetooth headphones,
  and players with the GC9503V display panel.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays.

## Known issues

- GIF, BMP and TIFF covers don't work.
- A song already in the library whose cover has the wrong type label may stay without it until the song is copied again.
- Everything listed for [Beta 10.4.4](Y2-LINUX-1.0-BETA-10.4.4.md#known-issues) still applies.

## Technical appendix

- Only Reborn changed. Now Playing's picture comes from the same worker as the lists' covers; its old cache files are deleted.
- Largest covers: JPEG 64 megapixels (progressive 24), PNG and WebP 16, 32 MB a file.
- No change to the kernel's code, memory, partitions or the format of stored data.
- Images built from Linux `c282a5ce`, Reborn `57fa5c53`.
