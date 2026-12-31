# Y2Linux 1.0 Beta 10.4.3: lyrics from online

Release `1.0.0-beta.10.4.3`, Y2Reborn `1.0.0-beta.10.4.3`, kernel `6.18.71-y2linux-1.0.0-beta.10.4.3`, update sequence 27400,
root `2026.08-platform-v1.389`. GitHub release `baseline-369` (build 369). Previous release:
[Beta 10.4.2](Y2-LINUX-1.0-BETA-10.4.2.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Find Lyrics Online** (Settings → Music & Storage, off at first): when you open Lyrics for a song that brings none, the
  player looks for them on [LRCLIB](https://lrclib.net), a free service without accounts. It needs Wi-Fi the first time; what
  it finds stays on the player.
- **What is sent:** the artist, title, album and length of that one song, and the name and version of Reborn. Nothing is sent
  until you turn it on, and never for audiobooks, podcasts or radio.
- A song's own `.lrc` file or tags always come first. Your music files are never changed.
- **Wrong words?** Hold **Select** in Lyrics and choose **Wrong Lyrics**.

More: [lyrics](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/lyrics.md).

## How it was tested

- The platform gate, the platform's and Reborn's tests and the release image tests passed.
- **This version itself was not installed on a player.** It is Beta 10.4.2 plus the lyrics, and both were tried separately on
  the developer's player on the same day: 10.4.2 passed the [standard test](../../tests/README.md) (see
  [its report](Y2-LINUX-1.0-BETA-10.4.2.md)), and the lyrics were tried in a test build based on 10.4.1.
- In that test build, lyrics were found for 12 of 13 real songs, all of them timed. Also tried: the switch off (nothing is
  asked), lyrics after a restart and without Wi-Fi, a song's own file coming first, Wrong Lyrics, instrumentals, a song LRCLIB
  doesn't know, Wi-Fi returning while the page is open, and Clear Cache.
- **Not tested:** everything listed for Beta 10.4.2, such as battery use over a night and real Bluetooth headphones.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays.

## Known issues

- LRCLIB is filled by its users: some songs are missing, and some have the wrong words or times.

Everything listed for [Beta 10.4.2](Y2-LINUX-1.0-BETA-10.4.2.md#known-issues) still applies.

## Technical appendix

- One question to LRCLIB, and up to two looser ones when it doesn't know the song as tagged; the length must fit within two
  seconds. A pause the service asks for is kept. Answers lie in `cache/lyrics` in Reborn's data folder.
- When lyrics can't be read, the reason goes to the log, without the song's name.
- No change to the kernel, memory, partitions or the format of stored data.
- Images built from Linux `c4647541`, Reborn `0b516209`.
