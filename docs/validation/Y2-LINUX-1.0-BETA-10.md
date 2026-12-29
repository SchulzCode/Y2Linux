# Y2Linux 1.0 Beta 10: apps, skins, and a new look for finding your way around

Release `1.0.0-beta.10`, Y2Reborn `1.0.0-beta.10`, kernel `6.18.56-y2linux-1.0.0-beta.10`, update
sequence 25600, root `2026.08-platform-v1.374`. GitHub release `baseline-351` (build 351). Previous release:
[Beta 9.3.81](Y2-LINUX-1.0-BETA-9.3.81.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

Beta 10 brings together the skin store, the app store and the SDK of the last releases, and lays the menus out again.

- **App drawer.** Hold Back on Home. The wheel goes along the top row, the bottom row and on to the next page. Holding
  Select on an app offers Open, Update, Move, About This App and Remove; Manage has Update All and Start Screen. Apps is no
  longer a row on Home.
- **The store's first two apps**: Pinwork, a game about music boxes, and Cartridge, a Game Boy emulator without games.
- **Skins** is a place of Settings with a picture of every look; Get Skins has the community's.
- **Settings in two halves.** Nine places on the first page, each with how it is set beside it. On the pages under it, the
  settings are on the left and the one in focus is explained on the right, with its slider where it has one and how it came
  while it is set otherwise. The scroll bar between the halves is a soft fade.
- **Videos, audiobooks and podcasts browse alike**: Continue, folders, how much is left on every row. Podcasts have a place
  of their own (a Podcasts folder, or the genre Podcast). Films remember where you stopped and can be marked as watched.
  Search finds podcasts and videos.
- **Lists**: Delete…, Go to Artist with several artists, whole albums, artists and genres selected together, favorite
  artists first, Album Artists as its own row, genres by size, "The" and "A" kept when sorting, Play All and Shuffle All
  left out, chapters of a book hidden, Now Playing hidden on Home, Files Not Read.

- **SDK**: pictures, fonts of an app's own, shapes, up to 16 sounds at once, music that keeps its beat, web requests that send
  data, the volume buttons, and time to save when an app is left.
- **New readmes and website** explain Y2Linux as the platform, Reborn and apps on top of it, both stores and how to take part.

## Where things moved

| Before | Now |
| --- | --- |
| Home → Apps | hold Back on Home |
| Settings → Display & Skin → Skin | Settings → Skins |
| Settings → Library → Home Menu, Browsing | Settings → Home & Lists |
| Settings → Library → Storage, Wi-Fi Share, Last.fm, Scan for Music | Settings → Music & Storage |
| Settings → Battery → Battery Saver | Settings → Display & Battery |
| Smooth Scrolling, Lists Wrap Around, Fast Scrolling | Settings → Buttons & Wheel → Scrolling |
| Settings → System → Name | Settings → Bluetooth → This Player's Name |
| the FM Radio switch | hold Select on FM Radio in Radio |

## Fixed

- Changed buttons were lost when Back was pressed before Save Changes (Y2Linux #208).
- An `.m4b` audiobook with a cover stood among the videos; films without tags showed the file's ending and "Unknown".
- In lists of artists, the round corners of a row could stay over the page title.
- An app that was making sound while you left it could be stopped before it had saved.

## How it was tested

- The platform gate, 1,233 Reborn tests and the release image tests passed.
- On the developer's player: the drawer, its menu, Move (kept over a restart), Get Apps, Manage, opening and leaving an app;
  the places of Settings and their pages, the brightness slider, the gallery, changing to a skin and back; Restore Previous
  System; the new browsing and Delete. While the wheel turns, Settings and Skins draw a picture about every 32 ms, like the
  song list with 5,345 tracks.
- With the release build itself (351): installed over the air from 9.3.87 with settings, books and app order unchanged; Home, the drawer, Settings, Wi-Fi, the Skins gallery, Music, Search, Audiobooks and Videos looked at; songs played one after another; Pinwork opened as a user of its own and left. Settings and the gallery drew a picture every 31 ms while the wheel turned, none missed.
- **Not tested on a player:** Update and Update All with a real update, and more than one page of apps.

## Updating

Settings → System → Software Update → **Update Now**. Your music, playlists, settings, Wi-Fi networks, Bluetooth
pairings and apps stay. **Restore Previous System** (Settings → System → About, tap Version seven times, then
Diagnostics) goes back to the version you had; your apps then stand in their first order.

## Known issues

- Everything listed for [Beta 9.3.80](Y2-LINUX-1.0-BETA-9.3.80.md#known-issues) still applies.
- A song's full release date is not used for sorting yet (Y2Reborn #255).

## Technical appendix

- Plans: Y2Reborn `docs/ui/REBORN-APPS-SKINS-SETTINGS-PLAN.md` and `docs/ui/REBORN-UNIFIED-BROWSING-PLAN.md`; the
  [settings map](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/ui/REBORN-SETTINGS-MAP.md) says where each setting is.
- App kit: pictures, fonts, shapes, several sounds at once, web requests with data, `y2_play_in` and `y2_play_clock`,
  `y2_sound_waiting`, volume buttons. Interface 2 is unchanged.
- No kernel, memory, partition or `/data` schema change. The image gains 280 kB of skin pictures.
- Images built from Linux `6c2bb993`, Reborn `2bf05d47`.
