# Y2Linux 1.0 Beta 10.4: mixes from your own music

Release `1.0.0-beta.10.4`, Y2Reborn `1.0.0-beta.10.4`, kernel `6.18.71-y2linux-1.0.0-beta.10.4`, update sequence 26800, root
`2026.08-platform-v1.385`. GitHub release `baseline-363` (build 363). Previous release:
[Beta 10.3.2](Y2-LINUX-1.0-BETA-10.3.2.md). Build 362 was a test build.

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Music → For You** makes lists from the music on the player: Daily Mixes, On Repeat, Rediscover and Not Played Yet. It
  learns from what you play, finish and skip. [How it works](../FOR-YOU.md)
  ([Y2Reborn #229](https://github.com/SchulzCode/Y2Reborn/issues/229)).
- **Start Mix**: hold Select on a song, album, artist or genre.
- **Keep Playing** (Settings → Sound → Playback, off at first): similar songs go on when the queue ends.
- **Less Like This**: hold Select on a song in one of these lists.
- **Settings → Music & Storage → Listening History**: turn learning off, or clear what was learned. It stays on the player.

## How it was tested

- The platform gate, the platform's and Reborn's tests and the 601 release image tests passed.
- Build 363 was installed as an update on the developer's player (ST7701S panel) and passed the
  [standard test](../../tests/README.md):

| Step | Result | What was seen |
| --- | --- | --- |
| Start | passed | 1.0.0-beta.10.4, every health check is well, no kernel warning |
| Play | passed | 8 s of a song, no gap, no error |
| Sleep and wake | passed | slept with the kernel suspended (1x), woke up, USB and charging are back |
| Update | passed | the last update is Acknowledged, looking for updates works |
| Restart | passed | back after 24 s; 1.0.0-beta.10.4, every health check is well, no kernel warning |

- For You was tried there with 48 silent songs by six artists, removed afterwards. Songs played to the end, skipped songs and
  songs with the dark screen were recorded as they happened. A Daily Mix with the three artists of one genre was there after
  ten finished songs. Keep Playing added ten songs of that genre after an artist's last one. Start Mix and Less Like This
  worked.
- Last.fm was asked with the player's own key: it refused all thirteen reading methods tried.
- Speed: 120,000 songs are read for a list in 0.3 s on a computer. On the player this was not measured; the player's 5,345
  songs took less than 2 s.
- **Not tested:** weeks of real listening, a large library on the player, a Bluetooth headset, sleep without the cable,
  battery use, the other display panel (GC9503V) and Restore Previous System from this version.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays. The play counts you have are the start of the listening
history. **Restore Previous System** (Settings → System → About, tap Version seven times, then Diagnostics) goes back to the
version you had; it leaves the listening history alone.

## Known issues

- The mixes have not been judged with weeks of real listening yet.
- A list is shown from five songs on, and songs under 30 seconds are in no list, so a small library sees few lists.
- Suggestions for music that is not on the player are built but not in this version: since 1 December 2026 Last.fm answers
  such questions only for paying accounts. Scrobbling is not affected.

Everything listed for [Beta 10.3](Y2-LINUX-1.0-BETA-10.3.md#known-issues) still applies.

## Technical appendix

- New file `/data/reborn/state/listening.db` (SQLite): one row for each song that stops playing, and hearts, playlist
  additions and Less Like This. An older version ignores it. It is refused in images (`tools/production/privacy.py`) and is
  in no error report. What is recorded and how lists are made:
  [plan](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/ui/REBORN-FOR-YOU-PLAN.md).
- Three new settings in `session.json` with defaults; an older version ignores them.
- The build's Last.fm key file may say `"reads": true` once Last.fm answers the key; the suggestions appear then.
- No change to the kernel (only its name), memory or partitions.
- Images built from Linux `bb50cc61`, Reborn `0b0f72ab`.
