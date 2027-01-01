# Y2Linux 1.0 Beta 10.4.10: Wi-Fi no longer interrupts Bluetooth

Release `1.0.0-beta.10.4.10`, Y2Reborn `1.0.0-beta.10.4.10`, kernel `6.18.71-y2linux-1.0.0-beta.10.4.10`, update sequence 28400,
root `2026.08-platform-v1.399`. GitHub release `baseline-379` (build 379). Previous release:
[Beta 10.4.7](Y2-LINUX-1.0-BETA-10.4.7.md). 10.4.8 and 10.4.9 were test builds and are contained in this one.

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Turning on Wi-Fi** no longer interrupts music over Bluetooth.
- **A song you continue after starting the player** now counts: in the listening history, its play count and Last.fm.
- **Apps can show what you played,** if you allow it. Such an app reads your songs and when you played them. It can't change
  anything, doesn't see favorites, playlists or the wishlist, and isn't allowed to use the internet. No app in the store uses it yet.

## How it was tested

- The platform gate, the platform's and Reborn's tests and the release image tests passed.
- Installed over the air on the developer's player (ST7701S display panel), then restarted; the player's own checks passed.
- With AirPods (AAC), an earlier build with the same Wi-Fi fix turned Wi-Fi on 12 times: the longest gap in sending was 0.04 s, before
  the fix 0.7 s. On this build Wi-Fi came on three times during music without a gap.
- An app with the new permission was opened and left with a library of 5,345 songs. An app that also wants the internet was refused.
- **Not tested on a player:** other Bluetooth headphones and cars, a library of 20,000 songs with such an app, a night asleep, battery
  use, and players with the GC9503V display panel.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays.

## Known issues

- Everything listed for [Beta 10.4.7](Y2-LINUX-1.0-BETA-10.4.7.md#known-issues) still applies, except the interruption when Wi-Fi turns on.

## Technical appendix

- The Wi-Fi driver waited for the chip in a loop that never gave the processor away while it loaded its firmware. It sleeps now, and
  lets other work run between two pieces.
- Program interface 5: the permission `listening` ([plan](../planning/APP-LISTENING-PLAN.md)). The copy an app reads is in memory and
  is deleted when Reborn is back.
- No change to memory, partitions or the format of stored data.
- Images built from Linux `c5446181`, Reborn `fd27f81a`.
