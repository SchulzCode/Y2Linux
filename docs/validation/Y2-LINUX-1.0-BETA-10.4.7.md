# Y2Linux 1.0 Beta 10.4.7: a new Get Apps

Release `1.0.0-beta.10.4.7`, Y2Reborn `1.0.0-beta.10.4.7`, kernel `6.18.71-y2linux-1.0.0-beta.10.4.7`, update sequence 28100,
root `2026.08-platform-v1.396`. GitHub release `baseline-376` (build 376). Previous release:
[Beta 10.4.6](Y2-LINUX-1.0-BETA-10.4.6.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Get Apps** has a search at the top. Results appear while you type, by name, maker, category and description.
- **Categories:** Games, Music & Sync, News & Books, Tools. The button shows once the store has apps in two of them; today all
  three apps are games.
- **An app's page** shows its icon and pictures, also on the whole screen, and every detail under **More About This App**.
- **Order:** updates first, then new apps, and what you already have last.
- **Music no longer breaks up** shortly after a song starts when the next song takes long to open, for example with a very large cover.
- **Automatic error reports** wait until the music stops.
- **Wi-Fi repair** waits while music plays over Bluetooth.
- **Headphones that switch off** no longer count as a fault of the player's sound in error reports.

## How it was tested

- The platform gate, the platform's and Reborn's tests and the release image tests passed.
- Installed over the air on the developer's player (ST7701S display panel). Get Apps was tried with the list online before this release
  and with a copy of the new one: list, search with and without a match, app page, pictures. Get Skins, which shares the picture
  code, was looked at too. No gap in the music.
- Song starts with a 24 MB cover on the next song: 12 breaks in 12 starts on Beta 10.4.6, none in 12 on this build.
- An automatic report waited while music played and was made after the pause.
- The buttons were operated by software.
- **Not tested on a player:** the category list, installing and updating an app from the new page, the two Bluetooth changes (they
  have automatic tests only), other skins, a night asleep, battery use, and players with the GC9503V display panel.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays.

## Known issues

- Everything listed for [Beta 10.4.6](Y2-LINUX-1.0-BETA-10.4.6.md#known-issues) still applies.

## Technical appendix

- The signed app list names a category, a small icon and a checksum for each picture. Older versions ignore them.
- The decoder opens the next song on a thread of its own (F99). Reports are built once nothing plays (F100), the Wi-Fi repair waits
  for Bluetooth music (F101), and an output taken away is no failed audio part (F102).
- No change to the kernel's code, memory, partitions or the format of stored data.
- Images built from Linux `7651f154`, Reborn `a9fa765f`.
