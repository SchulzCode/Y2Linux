# Y2Linux 1.0 Beta 10.4.4: three fixes from your reports

Release `1.0.0-beta.10.4.4`, Y2Reborn `1.0.0-beta.10.4.4`, kernel `6.18.71-y2linux-1.0.0-beta.10.4.4`, update sequence 27600,
root `2026.08-platform-v1.391`. GitHub release `baseline-371` (build 371). Previous release:
[Beta 10.4.3](Y2-LINUX-1.0-BETA-10.4.3.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Recently Added** goes by when a song came to the player, not by the date of its file. Songs copied by iTunes or Finder keep
  their old date and used to land far down the list ([#224](https://github.com/SchulzCode/Y2Linux/issues/224)). It is the same for
  audiobooks and films. Songs that were on the player before this update keep their place.
- **The switch for the SD card as a USB drive** stays as you set it. On a player started without a cable it always showed Off,
  although the choice was saved ([#225](https://github.com/SchulzCode/Y2Linux/issues/225)).
- **Lowercase** scrolls cleanly on Home, where rows could overlap and the highlight stayed at the top, and Cover Flow shows a row
  of covers again ([#223](https://github.com/SchulzCode/Y2Linux/issues/223)). Other skins with two lists on one screen gain from
  the same fix.

## How it was tested

- The platform gate, the platform's and Reborn's tests and the release image tests passed.
- On the developer's player (ST7701S display panel) all three faults were seen on Beta 10.4.3 first, and were gone with this
  version. A song with a file date in 2019 came first in Recently Added.
- The [standard test](../../tests/README.md) passed: start, playing, sleep and wake, update check, restart.
- **Not tested:** a real start without a cable (the missing USB connection was simulated in software), copying with iTunes or
  Finder itself, a night asleep, battery use, real Bluetooth headphones, and players with the GC9503V display panel.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays.

## Known issues

Everything listed for [Beta 10.4.3](Y2-LINUX-1.0-BETA-10.4.3.md#known-issues) still applies.

## Technical appendix

- The library has a new column with the time a scan first found the song. Older versions ignore it, so going back is safe.
- Each list of a skin has its own scroll position; the page size comes from the longest list.
- Reborn keeps a copy of the skin in use. A changed built-in skin now needs a higher revision, so that the copy doesn't hide it.
- No change to the kernel, memory or partitions.
- Images built from Linux `bd12cb83`, Reborn `f299490d`.
