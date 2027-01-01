# Feature baseline until 1.0

Y2Linux and Reborn are in beta. Until 1.0 the goal is to make what is already there **reliable**, not to add
more. This page fixes the feature set at **1.0 Beta 9.3.48 (`baseline-300`)**: what the player does, what must not
change, and what waits until after 1.0. Contributions are measured against it; how to send one is in
[CONTRIBUTING.md](../CONTRIBUTING.md) (every change starts as an issue the maintainer approves).

## What Reborn is

**An offline, music-first player for the click wheel.** Your own music files on the player, found quickly and
played well, with a battery that lasts. Everything else (radio, audiobooks, Last.fm, video, skins) serves that or
stays out of its way. A feature belongs in Reborn when it makes listening to your own library better for most
people, works without a network, and costs no battery while it is not used. Things only some people want are for
skins and [apps](APPS.md), not for the core.

## The four kinds of change

| Kind | What it means | How to contribute it |
|---|---|---|
| **Fix** | Something in the baseline does not work as described here or in the guides: a crash, a hang, a wrong value, drain, a dropped connection, a skin that draws wrongly. | Propose it in an issue; after `approved`, open the pull request. |
| **Improve** | A feature in the baseline gets faster, uses less battery, holds its connection better or reads more clearly, **without** a new setting, a new file format or a different default. | Propose it in an issue; after `approved`, open the pull request with what you measured before and after. |
| **Change** | A feature in the baseline behaves differently by default, gets a new setting, or touches anything under [Frozen](#frozen-until-10). | Propose it in an issue; usually the answer is "after 1.0", unless the maintainer asked for it. |
| **New** | Anything not in the [feature set](#the-feature-set) below. | Not now. It goes on [After 1.0](#after-10) if the maintainer agrees it fits. |

If you are unsure which kind yours is, it is a Change: ask in an issue first.

## Frozen until 1.0

These are the parts where a change can break playback, charging, sleep or updates for players the developer
cannot test. They stay as they are; only Fixes for a proven fault are accepted, with evidence from a real Y2.

**Sound path**
- Wired output (headphone jack and speaker): **16-bit, 44.1 kHz only**, as on the stock firmware. Every source is
  converted to 44.1 kHz. The DAC's crystal clocks 44.1 kHz directly; other rates need the codec's PLL, which stock
  never runs and which stops the crystal on some players (Y2Linux #52, #54). No 24-bit, 32-bit, 48 kHz,
  bit-perfect or "hi-res" modes, not even behind an experimental switch.
- Bluetooth output: 44.1 kHz, codecs **SBC, AAC and LDAC**, picked as they are now. No new codecs (aptX, LC3, …).
- The DAC start-up sequence, crystal start, headphone levels, safe-volume warning and DAC filters.
- The audio formats played (list below). No new decoders or containers.

**Platform**
- Kernel, device tree, drivers, PMIC and charging values, sleep and wake, watchdog, partitions.
- Install, update, recovery and Restore Previous System: image format, signing, sequence numbers, rollback.
- The platform API (`docs/architecture/platform-api-v1.md` and its siblings): additions only with the maintainer's
  yes; nothing removed or renamed.

**Data the player keeps**
- Everything in `/data/reborn` (settings, session, library database, state), the playlist files and the skin
  format must stay readable by the version before, so that **Restore Previous System** keeps working. Schema
  changes only with a migration and the maintainer's yes.
- Skins: existing skins keep drawing the same. The skin format may only grow (new optional keys).

**Shape of the player**
- The nine Settings places (since Beta 10) and the rules in Reborn's `docs/ui/REBORN-SETTINGS-MAP.md` (at most five rows a page,
  every row explained). A new setting is a Change, not an Improve.
- Apps in the app drawer (hold Back on Home) and nowhere in the music player's own menus; Skins as a place of Settings.
- The places on Home, the Quick Menu's six tiles, the button and wheel defaults (Reborn Default layout).

## The feature set

What 1.0 is: these features, working well. Everything here is open for Fixes and Improves. **Early** marks
features that are in releases but tried on few players; they get Fixes, not growth.

**Library and browsing**
- Music from Internal Storage and the microSD card (FAT32, exFAT, ext4); automatic quick scans and Scan for Music;
  libraries up to 120 000 songs.
- Artists, albums, songs, genres, folders; Cover Flow or grid; covers from the folder or the file; sort orders as
  in Settings → Home & Lists; fast scrolling by speed and by letter.
- Search with live results and See All.
- Up Next (Play Next, Add to Queue, move, remove, history).
- Playlists (`.m3u`/`.m3u8`), made on the player or copied, written back to the file; Favorites.
- CJK, Cyrillic and Greek text.

- **Early:** For You: a listening history on the player, daily mixes, Start Mix, Keep Playing, and suggestions for music
  that is not on the player (built, waiting for a source). Added before 1.0 by the owner's decision of 2026-12-30
  ([how it works](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/ui/REBORN-FOR-YOU-PLAN.md)). No streaming and no
  downloads.

**Playback**
- FLAC, ALAC, MP3, AAC/M4A, Opus, Ogg Vorbis, WAV, AIFF, APE, WavPack.
- Gapless, crossfade (up to 12 s), shuffle by song or album, repeat, sleep timer, lyrics (`.lrc`, tags and, when turned on, LRCLIB online).
- Five-band equalizer with presets, 48 AutoEq profiles and own `ParametricEQ.txt`, one equalizer per output;
  Normalize Volume (ReplayGain), balance, three headphone levels, DAC filter.
- Internal speaker when nothing is plugged in; the music moves to headphones when they are.
- Audiobooks: place per book, chapters, speed per book (0.5–2×), series, authors, folders.
- **Early:** Podcasts from storage: a `Podcasts` folder with a folder per show, with an audiobook's place, speed and
  finished mark. No feeds and no downloads. Added before 1.0 by the owner's decision of 2026-12-29
  ([plan](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/ui/REBORN-UNIFIED-BROWSING-PLAN.md)).

**Wireless**
- Bluetooth headphones and speakers (SBC, AAC, LDAC), reconnect after sleep, absolute volume, the player's name.
- Wi-Fi: networks, Other Network, time zone from the network.
- Internet radio from radio-browser.info, favorites, own `.m3u`/`.pls` lists.
- FM radio on players whose hardware receives it (**Early**).
- Last.fm scrobbling with QR sign-in and an offline queue.
- Wi-Fi Share (file browser on the home network).
- Software Update over Wi-Fi, update notifications, What's New.
- Error reports.

**Everyday**
- USB music transfer (MTP) while charging; SD card as a USB stick (**Early**).
- Deep sleep when the screen turns off; Power wakes it; Battery Saver; charging and power-off on a charger.
- Quick Menu (hold Power).
- Videos from storage with subtitles, browsed like music: folders, Continue, Watched (**Early**; owner's decision of
  2026-12-29). Since 2027-01-01 apps may add videos with the permission `video`, as they add music
  (owner's decision). Otherwise fixes only.

**Look and feel**
- The shipped skins, Reborn's own look and Reborn Light; skins copied into `Skins`.
- **Early:** the skin store (**Get Skins**, the gallery and submission on the website), added before 1.0 by the owner's
  decision of 2026-12-28 ([how it works](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/SKIN-STORE.md)). No
  ratings, accounts or uploads from the player.
- **Early:** apps and the app store (**Get Apps**, with search and categories), by the owner's decisions of 2026-12-29 and 2027-01-01
  ([how it works](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/APP-STORE.md)). No ratings, accounts or payments.
  Apps may read what was played with the permission `listening` (owner's decision of 2027-01-01): read only, never with the internet.
  E-books are an app, not a part of Reborn (owner's decision of 2027-01-01, [Y2Linux #151](https://github.com/SchulzCode/Y2Linux/issues/151)).
- Home order, Cover Flow on/off, wrap-around lists, wheel click, haptic ticks, button layouts (In Menus, On Now
  Playing, Screen Off), Hold Time, Smooth Scrolling, brightness and Screen Off After.

**Always welcome** (still proposed in an issue first, see CONTRIBUTING.md)
- Fixes and Improves as defined above, especially: battery drain awake and asleep, Bluetooth and Wi-Fi
  reliability, scan and browsing speed, memory and CPU per frame.
- New skins as skin folders that need no engine change, and fixes to existing skins.
- Documentation, translations of guides, tests for existing behaviour.

## After 1.0

Not rejected, just not now. Issues for these stay open with the label `after-1.0`; pull requests for them are
closed with a link here, so keep the branch in your fork. Each needs the maintainer's yes before work on it
starts again, and some of it fits an app better than the core.

| Area | What waits | Open issues and pull requests |
|---|---|---|
| Sound path | 24-bit, 48 kHz or higher, bit-perfect, USB DAC output, headphone measurement | [Y2Linux #162](https://github.com/SchulzCode/Y2Linux/issues/162), [Y2Linux #163](https://github.com/SchulzCode/Y2Linux/issues/163) (PR), [Y2Reborn #232](https://github.com/SchulzCode/Y2Reborn/issues/232) (PR), [Y2Reborn #167](https://github.com/SchulzCode/Y2Reborn/issues/167) (PR) |
| Media servers and network sources | Streaming inside Reborn from Navidrome, Jellyfin, Plex, Subsonic, Audiobookshelf, network shares, any cloud. Copying music and videos from them onto the player is a matter for apps since Beta 10.1 and 10.5: [SYNC-APPS.md](developer/SYNC-APPS.md) | [Y2Reborn #190](https://github.com/SchulzCode/Y2Reborn/issues/190), [Y2Reborn #127](https://github.com/SchulzCode/Y2Reborn/issues/127) (PR) |
| Other software on the player | Sockets into Reborn, import APIs, plugins inside Reborn (separate programs: [PROGRAMS.md](developer/PROGRAMS.md), owner decision 2026-12-27) | [Y2Linux #168](https://github.com/SchulzCode/Y2Linux/issues/168) (PR), [Y2Reborn #243](https://github.com/SchulzCode/Y2Reborn/issues/243) (PR), [Y2Reborn #226](https://github.com/SchulzCode/Y2Reborn/issues/226) |
| Video beyond what plays today | Streaming and downloads inside Reborn, more formats. Copying videos onto the player is a matter for apps since Beta 10.5 | [Y2Reborn #230](https://github.com/SchulzCode/Y2Reborn/issues/230) (PR) |
| New listening services | ListenBrainz and other scrobblers, podcast feeds and downloads | [Y2Reborn #211](https://github.com/SchulzCode/Y2Reborn/issues/211), [Y2Reborn #19](https://github.com/SchulzCode/Y2Reborn/issues/19) |
| New library features | Ratings, CUE sheets, Y2Wrapped (a year of listening to look back on and share) | [Y2Reborn #184](https://github.com/SchulzCode/Y2Reborn/issues/184), [Y2Reborn #136](https://github.com/SchulzCode/Y2Reborn/issues/136) |
| Translations of the player's own text | A Language setting (Czech first) | [Y2Reborn #146](https://github.com/SchulzCode/Y2Reborn/issues/146) |
| Developer access | SSH over Wi-Fi | [Y2Linux #159](https://github.com/SchulzCode/Y2Linux/issues/159) |
| Radio | HLS-only stations (BBC and others): a known gap; ask in the issue before working on it | [Y2Linux #137](https://github.com/SchulzCode/Y2Linux/issues/137) |

Smaller requests for new settings or different defaults (volume step, auto shutdown, sleep timer on start, colours,
sort options, letter scrolling, Wi-Fi Share password and similar) are **Changes**: the maintainer decides each one
in its issue; until then no pull request.

Ideas that will not be built at all are in [NOT-PLANNED.md](NOT-PLANNED.md).

## When this page changes

The maintainer moves the baseline at a release, never inside a pull request. Moving an item from After 1.0 into
the feature set is a maintainer decision, written here first.
