# Scope audits

Before a milestone, or a change of hardware, memory or production scope, the state is compared with real evidence and
written down here, newest first. Open work is in the [roadmap](roadmap.md). Audits before November 2026 are in the
[archive](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/planning/roadmap-gap-audit.md). An entry is not changed afterwards, except for its results.

## Standing milestone-boundary rule

**At every major milestone boundary, repeat this gap audit and update the roadmap
from real hardware evidence before proceeding.** Apply it before phase activation,
exit/closure or a material change in hardware/memory/production scope. Root
`AGENTS.md` links this rule so it remains visible in future sessions.

The boundary review must:

1. Compare current blueprint/owner decisions, repository changes, all active
   issues/epics, retained validation and actual hardware results. Record date,
   revision, tested artifact identity when known, evidence origin and limitations.
2. Refresh every coverage row using this classification vocabulary. Separate
   working narrow behavior, untested driver availability and planned work. Preserve
   older failures/history with explicit superseding notes; do not invent missing
   timings, hashes, firmware selection or hardware success.
3. Reconcile dependency/phase gates, accepted risks, unresolved backup/calibration
   requirements and the next smallest blocker. An experiment's accepted risk is
   not a permanent production waiver. Honor all later explicit owner decisions.
4. Link each material gap to an existing issue/epic; add only a missing high-level
   bookmark when necessary. Decompose only the next evidence boundary. Record
   whether the next phase is ready, partially ready or blocked and why.
5. Update this audit, relevant knowledge pages, roadmap and GitHub milestone/epic
   status before proceeding. Hardware authorization remains separate.

An audit is a planning/evidence review, not an automatic test run. Future small
localized code changes use one clean build, affected tests, D08/layout/BOOTIMG
checks and final size/hash. Architecture/memory/packaging changes, new hardware
subsystems, milestone qualification and release candidates use the appropriate
full verification boundary. Do not rehash the unchanged entire source tree or
redo ROM/SPFT provenance without relevant cause. A documentation-only request
never triggers a build or hardware operation to fill a missing audit datum.

## Apps follow the owner's screen time, and may keep the screen on: scope audit — 2027-01-01

**Boundary:** a new call of the program interface inside the 1.0 feature freeze. [Y2Reborn #437](https://github.com/SchulzCode/Y2Reborn/issues/437) asks for it; the owner decided on
2027-01-01 to build and release it.

**Evidence:** reading the code: the session darkened the screen of every app after a fixed 60 seconds, whatever Screen Off After said. One player's report estimates
about 150 mA with the screen on, roughly 8 hours from a full battery.

| Part | Before | With this change |
| --- | --- | --- |
| Time until dark in an app | 60 seconds | Screen Off After, as Reborn leaves it in `/run/y2/screen-timeout`; 60 seconds without it |
| Screen on without a button | not possible | `y2_keep_lit`, said again every 30 seconds by the SDK |
| What ends it | | the app, Power, 90 seconds without hearing from the app, 15 % battery, three hours without a button |
| Permission, `api` | | none, unchanged: older players take no notice |
| Kernel, partitions, sleep | | unchanged |

**Gate decision:** build, host tests, a test build on the owner's player, then release.

## Books, an e-reader app: scope audit — 2027-01-01

**Boundary:** e-books stood under "After 1.0" in the feature baseline, and [#151](https://github.com/SchulzCode/Y2Linux/issues/151) was closed on
2026-12-15 because a reader "would be a whole second app to keep working". The app store exists since then, and the owner changed the decision
on 2027-01-01: a reader as an app of its own. Nothing of it goes into Reborn.

| Part | With this change |
| --- | --- |
| System, kernel, partitions, SDK | unchanged: interface 2, permission `files` (reading) alone, no internet |
| Reborn | unchanged |
| App | `community-apps/book-reader` in Y2Reborn: EPUB, FB2, HTML, Markdown and plain text. No DRM, no PDF |
| Files from outside | every size is limited, fonts in books are not used; tests damage books at random under the compiler's memory checks |

**Evidence, on the owner's player (1.0 Beta 10.5):** a chapter of *Moby Dick* (62 KB) is laid out in 27 ms, a page of text drawn in under 10 ms; a cover that fills the
page takes 0.6 s the first time. 4 MB of memory, no CPU time while a page is only shown. Dark after 60 s, back with Power; place and bookmark
were saved, and Reborn came back. The owner tried it the same day and likes it.

**Gate decision:** version 1 may be built and tried on the owner's player. Publishing it is a decision of the owner, after they have read with it.
The owner decided on 2027-01-01 to put it into the store, with a short guide as its first book.

**Owed on the player:** the battery used in an hour of reading.

## Apps may add videos, and ask for the battery (interface 6): scope audit — 2027-01-01

**Boundary:** a new permission for apps inside the 1.0 feature freeze, and videos from a new source. Owner request 2027-01-01: "do the sdk
update and media sync 3 now". It is steps 2 and 3 of the entry below.

**Evidence (origin, limits):** the findings of the entry below, on the owner's player; a real Jellyfin 12.4 on a PC, with the app in the
simulator; then build 380 on the owner's player, with that server over USB: two films and three episodes, then a film of two hours with the
screen off (360 MB in 75 s, app at 7 MB of memory, no card error).

| Part | Now | With this change | Checked |
| --- | --- | --- | --- |
| Writing to the storages | `App Music/<id>`, by the session | also `App Videos/<id>`, the same code with other file kinds | session tests: own folder, own permission, wrong kinds refused |
| Large files | songs, written back at the end | written back every 16 MB, so that the last step doesn't wait for a gigabyte | 360 MB at 4.7 MB/s on the player's card, no growth of memory |
| 4 GB on FAT32 | never reached | the SDK says so beforehand, the app leaves such a file out | test |
| Converted videos | | the app checks the pieces and the length of the MP4 and keeps none that is short | converter killed on purpose: not kept, whole the next time |
| Battery | an app can't see it | percent and charging, for every app; nothing else | session and SDK tests |
| Reborn | | a cloud at synced songs, videos, albums and playlists, in every skin; "Synced By" in Song Info | tests, pictures of all shipped skins |
| Long converted films | Reborn refused one of two hours: opening a file may read 32 MB, and each piece's header is read (45 MB) | for MP4 a quarter of the file's size more, and every folder is looked through once after the update | found on the player with build 380; a test with 3,000 pieces fails without the change |
| Kernel, partitions, decoder | | unchanged | |

**Gate decision:** build, host tests and a test build on the owner's player. Publishing stays a decision of the owner.

**Owed on the player:** a long film over Wi-Fi instead of USB, its battery use, a card pulled during a sync.

## Media Sync, our own sync app: scope audit — 2027-01-01

**Boundary:** the entry of 2026-12-29 said "no sync service of our own". The owner changed that on 2027-01-01: one app for music
and videos from several servers, the simplest way to connect for each, easy to extend, and a mark in Reborn for what was synced.
Plan: [MEDIA-SYNC-APP-PLAN.md](MEDIA-SYNC-APP-PLAN.md).

**Evidence, on the owner's player (build 379) and a temporary Jellyfin 12.4 on a PC, 2027-01-01:**

| Question | Result |
| --- | --- |
| Can an app find servers? | Yes: a broadcast from inside the sandbox found the owner's Jellyfin |
| Can a phone open a page of the player? | Yes, from another device in the same Wi-Fi, with a form sent back |
| Does a broken conversion show? | No: with the converter killed, the load ended with status 200 and a playable film of 130 instead of 240 s. The app has to compare the length |
| Does Reborn seek in a converted film? | Yes: 180 s, 20 s and 232 s, sound and picture right, no error |
| Login in the address (`api_key`) | Refused by Jellyfin 12.4: the token goes into the header |

| Step | System change |
| --- | --- |
| 1. Music (Jellyfin, Subsonic) | None: interface 3, permissions `network` and `music`. The SDK gets a phone form, a search in the home network and a check before a song is kept; all of it is part of the app |
| 2. The mark in Reborn | Reborn only; the path of a file tells |
| 3. Videos | New permission `video`, interface 6. Needs an entry of its own before it is built |

**Gate decision:** step 1 may be built and tried on the owner's player. The owner decided on 2027-01-01 to put it into the store.

## Apps may read the listening history (interface 5): scope audit — 2027-01-01

**Boundary:** a new permission for apps inside the 1.0 feature freeze; private data leaves Reborn's folder for the first
time. Owner request 2027-01-01, after an app that counts plays was submitted
([#416](https://github.com/SchulzCode/Y2Reborn/issues/416)): open the history to apps for better data, then "build the listening permission
like you planned". [Plan](APP-LISTENING-PLAN.md).

**Evidence (origin, limits):** the submitted app reads `.scrobbler.log`, which has no heard time, skips, genre, album artist or time zone, and
parses tags itself. Tried on the owner's player with build 379 (1.0 Beta 10.4.10, test build).

| Part | Now | With this change | Checked |
| --- | --- | --- | --- |
| History | Reborn alone | a copy with chosen fields, made when such an app opens, in memory (`/run/y2`), deleted when Reborn is back | tests in Reborn; the database is never handed out |
| Private parts | in `listening.db` | hearts, playlists, wishlist, origin and Last.fm's plays are not in the copy | a test looks for each |
| Internet | `network` for any app | refused together with `listening` | session, SDK and store tests |
| End of Reborn | waits 1.5 s for the history | 3 s when a copy is made, of the 5 s the session gives | on the player with 5,345 songs: 0.06 s at 16 plays, 0.4 s at 20,000 (build 378), 1.9 s at 300,000. NOT measured with 20,000 songs |
| Kernel, partitions | | unchanged | |
| Memory | | the copy: 11 MB at 300,000 plays and 20,000 songs, under 1 MB for a usual year | 10.5 MB at 300,000 plays and 5,345 songs on the player |

**What stays possible:** an app could keep what it read in its own folder and ask for `network` in a later version. The player says
"New in this version" before an update, and the store's review list points at it.

**Seen on the player:** the last song is in the copy, the copy is gone when Reborn is back, the app can't open it by itself, 10.4.8 refuses
the app (`needs_newer_player`), and one that also wants `network` is refused. **Found by it:** a song that went on after a start was never
written down, because the queue knows only its files until the library is read; older than this change, fixed with it.

**Owed:** a library of 20,000 songs.

## Logging (kernel log kept at every level, watchdogs that only report): scope audit — 2026-12-31

**Boundary:** kernel configuration and pstore change, new report triggers, a second route on the receiver. Owner
request 2026-12-31: "do the full work of what you proposed to me so everything you found".

**Evidence (origin, limits):** 1,031 error reports from 379 players and 508 issues of both repositories. Of 214
unclean restarts 162 left no kernel text: the console's level 3 also limited what pstore kept. `reborn_failure` was
never sent although at least 27 reports hold a failed required part. 73% of Reborn's health events said only
`truncated`. `kernel_warning` named 44 of 51 reports with a dark display. 73 of 264 drain reports were at 10-15 mA.

| Part | Now | With this change | Checked |
| --- | --- | --- | --- |
| Kernel text of the last start | level 3 | every level in pstore (0073-0075); the console stays at 3 | compiled for 6.18.71; NOT on a player |
| Stuck tasks, stalled workqueues | silent | logged (`DETECT_HUNG_TASK`, `WQ_WATCHDOG`), no restart | compiled; power cost asleep NOT measured |
| Memory, CPU and I/O pressure | off | `PSI` on, read when an incident happens | compiled; cost NOT measured |
| Display, charger, pin and Wi-Fi driver lines | repeated | changes and errors only, rate-limited | compiled; amount NOT seen on a player |
| Triggers | 11 | 16, kept until a report could be made | unit tests, recorded cases |
| Receiver | `/v1/report` | also `/v1/weekly` | `node --test`; NOT deployed |

**Owed before a release:** a start and a night asleep on the owner's player (drain with and without this kernel), a
forced crash read back from pstore, one dropout incident over Bluetooth, the receiver deployed first.

**Gate decision:** source work only. Not a build, flash or release authorization.

## For You before 1.0: admission, 2026-12-30

**Boundary.** The feature set. Smart mixes and suggestions stood under After 1.0; the owner approved the plan with its four
decisions on 2026-12-30 and asked to have it built, tested and published. Kernel, memory map, partitions, sound path and
hardware scope do not change.

**Evidence.** Source at Y2Linux `a496d68d` and Y2Reborn `20a14c48` (Beta 10.3.2, `baseline-361`). The owner's player, read
over SSH on 2026-12-30: 5,345 songs, of which 5,000 are one-second test files, and 56 counted plays of 13 songs. It can
show whether recording, speed and sleep are right; it can't show whether the mixes are good.

| Area | Before | Now in source |
| --- | --- | --- |
| Data in `/data/reborn` | `state/play-stats.json`: a count for each file | The same file, and `state/listening.db` beside it. An older version ignores it |
| Settings | | Three new switches with defaults; an older version ignores them |
| Network | Last.fm receives plays | The same. Asking Last.fm for similar music is built but hidden: it refuses keys without a Pro account since 1 December 2026 (error 33, seen on the player) |
| Privacy | | The history is refused in images and is in no error report |
| Energy | | One small write when a song ends, on a worker that finishes before sleep; no new wake-up |

**Results.** Build 363 on the player: recording, Daily Mix, Start Mix, Keep Playing, Less Like This, sleep and restart work
([report](../validation/Y2-LINUX-1.0-BETA-10.4.md)).

**Open.** A source for music that is not on the player: the owner chooses. Taste needs weeks of real listening. Every value is a starting value.

## Version updates: Linux 6.18.71, Buildroot 2026.08.3 and the libraries — admission, 2026-12-29

**Boundary.** Kernel and userspace versions. The kernel stays on the 6.18 long-term branch; the memory map, partitions,
`/data` schema, features and hardware scope do not change. The owner chose the list and asked for a test build on their
player.

**Evidence.** Source at Y2Linux `c33bb685` and Y2Reborn `08763705` (Beta 10.1, `baseline-353`). The owner's player, read
over SSH on 2026-12-29, runs 1.0.0-beta.10.1 with kernel 6.18.56. Results on the player are added below.

| Area | Before | Now in source |
|---|---|---|
| Kernel | 6.18.56 | 6.18.71; 54 patches, 39 unchanged, 14 merged by the tool, `0058` (USB sleep) by hand |
| Buildroot | 2026.08 | 2026.08.3 |
| USB file transfer | uMTP-Responder before 2.0 | 2.0.0; our eight patches ported, emoji names now upstream's |
| Security and network | OpenSSL 4.0.3, curl 8.22, D-Bus 1.16.2, Dropbear 2026.94, OpenSSH 10.6p1 | 4.0.4, 8.24.0, 1.16.6, 2026.95, 10.6p2 |
| Media and Bluetooth | FFmpeg 9.0.2, BlueZ 5.87, Mesa 26.2.4 | 9.0.3, 5.88, 26.2.8 |
| Libraries and tools | GLib 2.90.1, SQLite 3.54.0, zlib 1.3.2, expat 2.9.0, PCRE2 10.49, libffi 3.8.0, exfatprogs 1.4.3, procps-ng 4.0.7, iperf3 3.22 | 2.90.3, 3.55.0, 1.4, 2.11.0, 10.50, 3.8.3, 1.4.5, 4.0.8, 3.22.2 |
| Rust crates | tar, serde, serde_json, libc, regex, flate2, dbus | their newest release in the same major version |

**Left out on purpose.** Linux 7.4, FFmpeg 9.1, OpenSSL 4.1, Mesa 26.3, fdk-aac 3, Rust 1.101, Buildroot 2026.11 and
Alpine 3.25: larger steps without a gain for the player now.

**Risk.** The kernel changed in files our patches touch: the MediaTek timer, display (CRTC, DSI), I2C, MUSB and the USB
network gadget. Those need a player: screen off and on, sleep and wake, USB network, file transfer and the touch wheel.

**Gate decision.** Source work, a test build and its installation on the owner's player are admitted. Publishing needs the
owner's word. Milestones stay as they are.

**On the player, 2026-12-29** (1.0.0-beta.10.2, build 354, sequence 25900; Y2Linux `2d79136d`, Reborn `4cca827c`; ST7701S
panel). Update installed and Acknowledged; health as on 10.1; no new kernel warning.

| Check | Result |
|---|---|
| USB file transfer | every file operation passes; 64 MiB 16.0 MB/s to the player, 37.8 MB/s back (10.1: 14.5 and 37.6); SSH 22 MB/s as before |
| Playback, wired output | MP3, FLAC up to 96 kHz, AAC and WAV play, pause, resume and seek; the 25 decoder fixtures pass |
| Video | nine of ten test videos: at most one frame dropped; 1440p in software drops 11-19 in 10 s (one run on 10.1: 3). FFmpeg 9.0.2 and 9.0.3 decode it equally fast on the player (24.0 ms a frame) |
| Sleep | one deep sleep of 42.5 s, RTC wake, `r13=0xe8060000`; Wi-Fi and SD card back. Run with the cable in; later rounds were refused because the service binds the gadget again (`gadget_unbound`) |
| Network, storage, screen | Wi-Fi, HTTPS (an expired certificate is refused), NTP; SD card 24 MB/s write, 69 MB/s read; Bluetooth radio and scan; menus, drawer, two apps |

One audio xrun at the start of a 1080p video did not come back in eight more starts.
Not tested on a player: how it sounds, a Bluetooth headset, the real wheel and buttons, sleep without the cable, battery
drain, the GC9503V panel, exFAT repair, Restore Previous System.

**Release, 2026-12-29.** The owner approved publishing build 354 as Beta 10.2. The open checks above are named in the release
notes.

## Beta 10: apps in their own drawer, Skins as a gallery, Settings with room — admission, 2026-12-29

**Boundary.** Production scope, Y2Reborn: the feature baseline's "shape of the player" changes (owner's word,
2026-12-29): nine Settings places instead of eight, Skins one of them, Battery part of Display & Battery, and Apps
off Home into the drawer. The image gains 280 kB of skin pictures. No hardware, kernel, memory, partition or `/data`
schema change. Plan: Y2Reborn `docs/ui/REBORN-APPS-SKINS-SETTINGS-PLAN.md`.

**Evidence.** Source at Reborn `7ffc6881` (Beta 9.3.83) with the redesign on top; host tests, the platform gate and
previews drawn on the computer in Reborn, Reborn Light and three skins. No player was read for this audit, and
nothing of the redesign has run on one.

| Area | Before | Now in source |
|---|---|---|
| Apps | a row on Home, All Apps, the drawer | the drawer only: order, updates, removing, start screen |
| Skins | a list under Display & Skin | a place of Settings, a gallery with pictures |
| Settings | eight places, up to six rows a page | nine places with a panel, up to five rows (Sound Quality six) |
| Saved state | `settings.json` | two new optional fields (`app_order`, `knows_drawer`); older versions skip them |

**Open before Beta 10.** On a player: the wheel in the drawer, holding Back, the gallery's and the panel's speed with a
large library, Restore Previous System with a changed app order. The unified media browsing work is tested in its own
session and belongs to the same release.

**On the player, 2026-12-29** (9.3.85 build 348, then 9.3.86 build 349; Reborn `ad852877`, Y2Linux `54142c75`, with the
unified browsing work merged). Wheel, menu, Move, Get Apps, Manage, opening and closing an app, the nine places with their
panel, the gallery and changing to a skin and back: as planned, driven by `rebornctl` and read off the screen. A
changed app order survives a restart. Frames while the wheel turns, 9.3.86: 31-33 ms apart in Settings and the gallery,
31 ms in the song list with 5,345 tracks, no missed frame. Restore Previous System to 9.3.84 starts normally; 9.3.84 drops
the app order when it next saves, so it starts from the default after updating again. A restored-from build is refused
afterwards ("downgrade/replay refused"), as designed: a newer sequence is needed.
Not tested on a player: holding the real Back button on Home, Update All and Update with a real update, more than one
page of apps.

**Gate decision.** Source work, a test build and its installation on the owner's player are admitted once the player is
free. Milestones stay as they are.

**Release, 2026-12-29.** The owner approved the name Beta 10, pushing and publishing. 9.3.87 (build 350) added Settings in
two halves on every page; the release build 351 (Linux `6c2bb993`, Reborn `2bf05d47`) was installed over the air and looked
through on the owner's player: state files unchanged, 31 ms a frame in Settings and the gallery, no missed frame, an app
opened as a user of its own and left. Still open, and named in the release notes: Update and Update All with a real update,
more than one page of apps.

## Sync apps before 1.0: scope audit — 2026-12-29

**Boundary:** a new user feature inside the 1.0 feature freeze, by the owner's decision ("make sync apps a possibility so
the community can build them"): apps may add music. The program interface goes from 2 to 3 with one more permission,
`music`. No hardware, kernel, memory-layout or partition change, and no sync service of our own.

**Evidence:** the program interface is on the owner's player since 9.3.76 and isolated since 9.3.80. Until now the only
writable place of an app is `/data`, and files above 8 MB can't be loaded, so no app could sync. The SD card's write
windows are in use by USB, Reborn, reports and the radio firmware.

| Area | Before | Now |
| --- | --- | --- |
| Apps | read storages (`files`) | + one folder each, `App Music/<id>`, written by the session daemon and never by the app |
| Session daemon | hands out read-only descriptors | + one thread that receives a file, checks space, kind and name, and renames it into place |
| SD card | windows for `usb`, `reborn`, `report`, `radiofw` | + holder `app`: 30 s, renewed while writing, released when the app ends |
| Internal Storage | written by USB, Wi-Fi Share, Reborn | + apps, down to 64 MB free (card: 16 MB) |
| Library | quick scan whenever Reborn starts | unchanged: it finds what an app added |
| Sleep | `keep_awake` of an app | unchanged; a sync holds it |
| Older players | interface 2 | refuse such an app with "needs a newer Y2Linux" |
| Store | apps read by a person | + what a sync app has to do ([SYNC-APPS.md](../developer/SYNC-APPS.md)) |

**Device checks owed before publishing:** large files on both storages with their speed; Wi-Fi lost, app left and app killed
during a load; card pulled during a load (needs the owner); full card; screen off; new, replaced and deleted songs and a
playlist in the library afterwards; the card protected again after the app.

**Results on the owner's player, 2026-12-29 (test build 352, Music Sync):** 300 MB onto the card in about 12 s and onto
Internal Storage in about 10 s, from a server on the player; 10 songs (45 MB) from a public Navidrome over Wi-Fi at about
3 MB/s, most of it with the screen off. App left, app killed and connection cut during a load: no part of a file stayed and
the card's window closed. Internal Storage full, with the size told and not told: said so, nothing stayed. New, replaced and
removed songs and a playlist with its cover were right in the library after leaving the app (removed: seen on the card).
Release build 353: Wi-Fi off for about 12 s during a load, the sync went on by itself.
**Still owed:** the card pulled during a load; a full SD card; battery use of a long sync.

**Gate decision:** source work on the branch `sync-apps` in both repositories, and a test build on the owner's player.
Publishing is the owner's decision.

## One way to browse every kind of media — admission, 2026-12-29

**Boundary.** Production scope, Y2Reborn only: Videos and Audiobooks get Music's kind of start page, folders and
menus, and podcasts copied to the player get a shelf (owner's word, 2026-12-29). No hardware, kernel, memory,
partition or `/data` schema change. Plan: Y2Reborn `docs/ui/REBORN-UNIFIED-BROWSING-PLAN.md`.

**Evidence.** Source at Reborn `42f5ba05` (Beta 9.3.81), previews drawn on the computer, the open issues of both
repositories read on 2026-12-29. No player was read for this audit.

| Area | Before | Plan |
|---|---|---|
| Videos | one flat list, resume not shown | start page, folders, Continue, Watched |
| Audiobooks | one list | start page, authors, folders |
| Podcasts | songs, or audiobooks | a shelf of their own, from storage only |
| State files | `videos.json`, `books.json` | the same shapes; `videos-seen.json` is new and unknown to older versions |

**Gate decision.** Source work, a test build and its installation on the owner's player are admitted. Milestones stay
as they are. Pushing and publishing wait for the owner.

## Apps for everyone: isolation, SDK and store — admission, 2026-12-29

**Boundary.** Production scope: apps change from "root, install only what you trust" to isolated programs with
permissions, an SDK and a store (owner's word, 2026-12-29). Kernel: two options, `CONFIG_SECCOMP` and
`CONFIG_SECCOMP_FILTER`. No memory layout, partition or `/data` schema change. Plan:
[APP-PLATFORM-PLAN.md](../design/app-isolation.md).

**Evidence.** Owner's player, read over SSH on 2026-12-29: release 1.0.0-beta.9.3.79, kernel 6.18.56, one app installed
(`hello`, root). Nodes of the eMMC, I2C, input, sound and display are root's, mode 0600; no setuid file; `/data` is
`nosuid,nodev`. Open to any user today: the system bus socket, `/media/internal`, some folders of `/data`, the
kernel log. The kernel has neither seccomp, namespaces, cgroups nor an LSM. Image is 11.1 of 12 MiB.

| Area | Before | Plan |
|---|---|---|
| An app's rights | root | own user, no privileges, seccomp, limits |
| Files, sound, network | everything | by permission, named before installing |
| Developer's side | C library with libdrm, one page | SDK with simulator, tool, examples, guide |
| Getting apps | by hand | by hand, and a signed store built from public source |

**Gate decision.** Source work, offline qualification and an image build are admitted. Milestones stay as they are.
Flashing, pushing, publishing and putting the store online wait for the owner. The checks in the plan's "Before a
release" are open until done on a player.

## Skin store before 1.0: scope audit — 2026-12-28

**Boundary:** a new user feature inside the 1.0 feature freeze, by the owner's decision ("i want this before version
1.0"): downloading community skins on the player, a gallery and a submission page on the existing website, no server. No
hardware, kernel, memory-layout, partition or platform-API change. Host work only; no device access, build or flash in
this audit.

| Area | Before | Now |
| --- | --- | --- |
| Skins on the player | shipped, or copied by hand | also downloaded into `Skins`, from a list signed with Ed25519 (Reborn `docs/SKIN-STORE.md`) |
| Network | radio, Last.fm, updates, reports | + HTTPS to GitHub Pages through `curl`, only while Get Skins is open |
| SD card | written in windows for playlists, Wi-Fi Share | the same window for installing or removing a skin that lies there |
| Memory | film texture used by films | also shows a store picture (480 × 360), only while no film is loaded |
| Sleep | busy: scan, tasks | + a skin download (at most 8 MB; a stalled one ends after 20 s) |
| Start | a skin that ends Reborn ends every start | held back after two starts that lasted under 20 s |
| Shipped skins | 22 | unchanged in the first release with the store; dropping them is a later release of its own |

**Device checks owed before publishing:** download, use, update and remove on Internal Storage and on an SD card; the time
to unpack and load the largest skin; pictures on the real renderer; Wi-Fi lost during a download; screen off during a
download; a normal power-off right after the start (the start guard must not count it).

**Gate decision:** source work on the branch `skin-store` in both repositories. A test build, publishing and dropping the
shipped skins are the owner's decisions.

## Programs: Reborn separated from the platform — admission, 2026-12-27

**Boundary.** Production scope: replacement front ends and installed apps move from "After 1.0" into the platform
(owner decision, 2026-12-27; Y2Linux #189, #183, Y2Reborn #260). No memory layout, kernel, partition or `/data`
schema change. Plan: [PROGRAMS-PLAN.md](../design/programs.md).

**Evidence.** Owner's player, read over SSH on 2026-12-27: release 1.0.0-beta.9.3.72 (sequence 23000), update state
Acknowledged; root 325 MB free, `/data` 341 MB free of 770 MB, mounted `nosuid,nodev` (programs can run there);
`/media/internal` and `/media/sd` are `noexec`; `/data/apps` exists since the first data layout and is empty; Back is
on `event0`, Power on `event1`. 9.3.73 is published and not device-tested.

| Area | Before | Plan |
|---|---|---|
| Who is in front | `/run/reborn/*.pid` and `/usr/bin/reborn` by name | `/run/y2/front.json`, written by `session-daemon` |
| Sleep, shutdown, update health | Reborn's socket and process only | whichever program is in front |
| Start and restart | `reborn-supervise` (shell) | `y2-platform session-daemon`, same budget and failure screen |
| Other programs | none | installed from storage, opened from the home, or chosen as the home |
| Image without Reborn | not possible | builds and starts with a small launcher |

**Gate decision.** Source work, offline qualification and tests on the owner's player are admitted. Milestones stay
as they are. Before a release: start, sleep and wake, shutdown and update confirmation on the player with Reborn, and
the return to Reborn from a home that fails.

**Result, 2026-12-27.** All but power-off and the Back holds pass on the player with test build 328:
[player results](../design/programs.md).

## Power plan 2026-12: entry audit — 2026-12-03

**Boundary:** power behaviour of sleep, awake idle, playback, Wi-Fi and Bluetooth, and the diagnostics that measure
them; no new hardware subsystem, no memory or partition change. Owner request 2026-12-03 ("do all the points now")
for the plan in [POWER-PLAN-2026-12.md](POWER-PLAN-2026-12.md).

**Evidence (field error reports, 9.3.40–9.3.53, 59 reports from 31 players, read-only on the host):** energy records
and five-minute power-journal intervals labelled by runtime PM; per-boot sleep drain from `suspend_syncing` rows.
About one boot in five sleeps at 25–36 mA instead of 1–6 mA with identical logged sleep state; the dark awake floor
is 55–70 mA with DORMANT 3 % of awake time; dark wired playback ≈ 103–118 mA. Limitation: no current sensor or
meter; the awake figures are the stock OAM model, the sleep figures voltage-estimated per boot. No device access,
no build or flash in this audit.

| Area | Before | Plan |
| --- | --- | --- |
| Why the player is awake | unknown (energy states only) | Reborn's reason per second, output, cores, Bluetooth connected/streaming |
| Bad-sleep boots | invisible unless the reporter writes | per-run sleep drain, automatic `sleep_failure` report ≥ 10 mA over ≥ 3 h |
| Sleep-entry evidence | SoC/PMIC fields only | GPIO lines, regulators, radio chip line, pin fingerprints |
| Crossfade | heavy class all session | heavy only around a track change |
| Wi-Fi during dark local playback | on | off after 5 min unless a stream or task needs it |
| Unused Bluetooth while dark playback | powered, paging | off after 10 min, on at the screen wake |
| DORMANT during playback | refused for any lease | switch, default off, for an A/B |

**Gate decision:** source work in one test build; device checks in the plan before publishing. Phase 2 (the
bad-sleep fix) waits for a report from a bad boot with the 1c fields.

## Video decoder memory (CMA and compaction): boundary note — 2026-11-29

**Boundary:** material memory change (kernel memory management and a new reserved region), no new hardware
subsystem. Trigger: Y2Linux #145. Owner request 2026-11-29 ("do it all and prepare a new release").

**Evidence:** report 0132bce1 (install 4ff97dff, 9.3.42): every film refused by `y2-vdec` at configure (-12, 1 MiB
frames, 0–1 frames allocated), MemFree 12.8 MB, page cache 798 MB, buddyinfo Normal order 9/10 = 1/0. Reproduced on
the owner's player on 9.3.42 by reading ~1 GB of files (1080p: `13 frames of 3133440 bytes: -12 after 2 frames`);
the same clip used the hardware after `drop_caches`. The kernel had neither compaction nor CMA, so nothing could
rebuild order-9/10 blocks. Reborn itself: 74–88 MB RSS after 23–63 h, no growth.

| Area | Before | Now |
| --- | --- | --- |
| Kernel | `CONFIG_COMPACTION`, `CONFIG_CMA`, `CONFIG_DMA_CMA` off | on; `CONFIG_CMA_SIZE_MBYTES=0` (a Kconfig area would land in highmem) |
| Reserved memory | loader, radio window, ramoops | + `linux,cma`: 128 MiB, `reusable` (movable pages use it), `alloc-ranges` 0x90000000+0x18000000 in lowmem; same in the recovery tree (it may differ only in bootargs); reviewed in `dev_dtb.py` |
| Video decoder | `dma_alloc_pages` from the buddy allocator | unchanged call; served from the CMA area first, buddy as before on failure |
| Usable RAM | — | unchanged: the area holds page cache and anonymous movable pages while no film plays |
| Device checks | — | build 295 on the owner's player: area at 0xa0000000; with 13 MB free and `CmaFree` 0, the 1080p clip decoded in hardware (29 pictures dropped at the start, sound clock exact); music normal. OWED: overnight sleep/drain, a skin switch, long film sessions |

**Gate decision:** release candidate 9.3.43 (build 295), installed on the owner's player. Publishing is the
owner's decision after the owed sleep check.

## SD card as a USB drive (configfs mass storage for the SD card): scope note — 2026-11-26

**Boundary:** production scope change, no new hardware subsystem: the earlier rule "the host receives files
through the sole Linux filesystem owner, never raw writable blocks" (configfs/MTP composition above) gains one
owner-approved exception. Owner request 2026-11-26 ("people apparently hate MTP ... we start with only SD cards
for now, since I don't want to reformat the internal storage"). Plan:
[SD-DISK-MODE-PLAN.md](../design/sd-card-usb-drive.md).

**Evidence:** the MUSB peripheral path, configfs and the MTP+ECM composition run on every released player; the
kernel is 6.18 (`f_mass_storage` with `forced_eject`); Internal Storage is ext4 (unreadable on Windows/macOS),
SD cards are FAT32, exFAT or ext4 and already checked read-only on every admission (F49, #44).

| Area | Before | Now |
| --- | --- | --- |
| Kernel | `CONFIG_USB_CONFIGFS_MASS_STORAGE=n` | `=y` (production config only; the legacy `CONFIG_USB_MASS_STORAGE` gadget stays out, `dev_artifacts.py`) |
| Block export | none | only the SD card, only with the owner's switch on (off by default), only FAT32/exFAT, only unmounted by the player first (plain `umount`, never lazy); nothing on the player touches it while lent (`sd_on_computer`) |
| Internal Storage, Y2DATA, system partitions | MTP / never exported | unchanged |
| Records | — | `/data/system/platform/usb-sd-disk.json` (new, additive); `usb-transfer.json` gains `sd_disk` (contract `usb::SdDisk`) |
| Sleep | refused while a computer configured the gadget | unchanged (covers a lent card) |
| USB controller | FIFO endpoints 1–4 (MTP + ECM) | endpoint 5 added for the drive (test build 289 without it never bound the gadget); 7744 of 8192 bytes FIFO RAM after every IN FIFO became bulk-capable (test build 292: ECM bulk on the 16-byte endpoint 4 broke networking when booting with the drive on); a drive that fails to bind falls back to MTP |
| Image size | 12 MiB D08 cap | 11.0 MiB (test build 289) |
| Device checks | — | Linux host on build 290: drive, read 40 MB/s, Eject → back in 4 s, lend while playing from the card; OWED: Windows, macOS, writing, unplug without eject, FAT32 |

**Gate decision:** source work and an owner test build. Making it the default and publishing are the owner's
decisions.

## Power plan 2026-11: entry audit — 2026-11-24

**Boundary:** power behaviour of sleep, awake idle and Bluetooth; no new hardware subsystem, no memory or
partition change. Owner request 2026-11-24 ("can you just do all the steps in total?") for the plan in
[POWER-PLAN-2026-11.md](POWER-PLAN-2026-11.md).

**Evidence (owner's player, 9.3.39 `a3794d82`, boot `70c6fea1`, read-only over USB SSH):** a 23-h unplugged sleep,
47/47 clean INFRA_PDN entries, 47 maintenance wakes, SoC/PMIC golden rows unchanged from earlier audits (only the
known differences, VEMC3V3 among them). Awake: the Bluetooth BTIF/APDMA clocks refused 376 058 of 376 089 idle
attempts; deep idle 5 entries in 25 h. Limitation: no current sensor and no meter; drain is voltage-estimated and
the owner rules out comparing older numbers.

| Area | Before | Plan |
| --- | --- | --- |
| Maintenance wakes | fixed 30 min, fixed 2 s awake | backoff to 4 h while untouched and the battery is healthy; wake ends after the safety sample |
| Energy evidence | voltage only | time-per-state accounting with estimated currents until a meter calibrates them |
| Background work | separate timers | shared windows (awake anyway, charger, Wi-Fi up) |
| Awake idle with Bluetooth on | BTIF/APDMA always on (F37) | stock power-saving handshake, behind a switch |
| Kernel config | no cgroups | unchanged unless the freezer phase is taken |

**Gate decision:** source work phase by phase; an owner test build before publishing. Hardware authorization for
live register probes stays separate.

## Button Mapper (Customize > Buttons): scope note — 2026-11-13

**Boundary:** production scope, no hardware: Reborn's input router answers through button layouts instead of a
fixed table. Owner request 2026-11-13 ("a custom button mapper ... people can not lock themselves out ... buttons
when the device is turned on and when turned off"), then "do all as you think it is best". Plan:
[REBORN-BUTTON-MAPPER.md](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/ui/REBORN-BUTTON-MAPPER.md).

**Evidence (owner's player, 9.3.28):** `/proc/bus/input/devices` lists the five front buttons as
`gpio-keys-polled` (GPIO 6/7/9/10/54, no interrupt), the wheel on EINT 55, the volume buttons on the keypad and
Power on the PMIC; only `mtk-pmic-keys` is wake-enabled. The SPM suspend mask already includes KP and EINT
(`kernel/platform/spm-suspend-policy.h`); the PMIC's ~10 s Power reset is armed outside shutdown (F57).

| Area | Before | Now |
| --- | --- | --- |
| Input router | fixed table, two settings (Wheel on Now Playing, Buttons While Screen Off) | layouts in three layers (menus, Now Playing, screen off); Reborn Default = the old table, proven by the unchanged router tests; the two settings become a preset once |
| Power | sleep/wake, hold = Quick Menu | unchanged and in no layout |
| Lockout | — | layout check + a walk through the real menus before Save, Keep-or-Undo within 15 s, button pages, Quick Menu and keyboard answer as Reborn Default, a Quick Menu tile and Back held 5 s in the first minute bring Reborn Default back, unusable stored layouts fall back |
| Buttons while asleep | only Power wakes | unchanged: needs interrupt-driven front buttons and wake sources (kernel + sleep helper); a separate project with hardware evidence |
| Platform contract, kernel, images | — | unchanged; `/data` additive (`settings.buttons`) |
| Device checks | — | OWED on the owner's player: every lockout path, dark feedback, a remapped layout through a day |

**Gate decision:** source work and an owner test build. Publishing is the owner's decision.

## Wi-Fi Share (a web file browser on the player): scope note — 2026-11-12

**Boundary:** production scope, no hardware: Reborn gains a network service (plain HTTP on port 80) that lists,
receives, renames and deletes files on Internal Storage and the SD card. Owner request 2026-11-12 after #115
("make a plan for the wifi share mode ... implement this also"). Plan:
[REBORN-WIFI-SHARE.md](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/ui/REBORN-WIFI-SHARE.md).

**Evidence:** the player has had no listening service besides the owner-only SSH on the USB network; storage
writes from Reborn already go through the platform's SD write window (`media write --holder reborn`).

| Area | Before | Now |
| --- | --- | --- |
| Listening services | none for listeners | one, only while Settings → Library → Wi-Fi Share is on screen; a six-digit code from the screen, lockout after five wrong ones; unencrypted, said so in the guide |
| What it reaches | — | the two music roots; paths resolved inside them, links never followed, hidden names refused (tests) |
| SD card | read-only between writes | unchanged: each change inside a write window, renewed during an upload |
| Sleep | — | the player stays awake while the page is open |
| Platform contract, kernel, images | — | unchanged |
| Device checks | — | OWED: from a computer and a phone on the owner's Wi-Fi |

**Gate decision:** source work and an owner test build. Publishing is the owner's decision.

## FM radio re-entry: gap audit — 2026-11-12

**Boundary:** a hardware function that no release has switched on (the MT6627 tuner inside the radio chip, its
supply VCN28, the second I2S input of the audio front end) and a product function (FM under Radio). Owner request
2026-11-12: bring FM back, Radio with FM and Internet below it, a setting to hide FM on players that cannot
receive. Plan and the October evidence: [BETA-8-FM-PLAN.md](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/planning/BETA-8-FM-PLAN.md).

**Evidence (date, revision, origin, limits):** owner's player over USB network 2026-11-12, read-only: kernel
`6.18.56-y2linux-1.0.0-beta.9.3.25` (baseline-248); the connectivity device has no `fm` group; `vcn28` has no
user and is off; the radio firmware directory holds the seven radio files and no `mt6627_fm_v1_*`; ALSA has one
playback device and no capture device; no `Firmware` folder on Internal Storage. The owner's player is a
first-revision Y2 whose tuner receives nothing (owner, 2026-10-16 and again today); later revisions received FM
under the owner's Android app. The October work was never run on any player.

| Area | State before | Plan / gap |
| --- | --- | --- |
| Tuner driver | NOT IN MAIN (branch `beta8-fm`, never run) | `connectivity/fm.c` as written in October: sequences byte-identical to the stock kernel in an emulator (`tests/test_fm.py`) |
| Supply VCN28 | off, no user | on only while FM is on (stock `hwPowerOn(LDO_VCN28)`), WMT function 1 |
| Audio | playback only | `Y2 FM Capture`: second I2S in as slave, rate converter, capture memory |
| Firmware | seven radio files on Y2DATA | two more, optional, from the owner's `system.img` (never in images); a player that has its radio firmware takes them from a later copy |
| Sleep | radios quiesced | a tuner left on is switched off before the kernel sleep; FM does not come back after a wake |
| Reborn | internet radio | FM Radio and Internet Radio below Radio; a switch to hide FM |
| Device checks | NOT_RUN | OWED on the owner's player: power-up and patch download, tune, signal read-out, capture stream, sleep with FM on, Wi-Fi and Bluetooth beside it. Reception can only be confirmed by owners of later revisions |

**Gate decision:** source work and an owner-only test build; the first power-up of the tuner on the owner's player
is part of that test. Not a release authorization: FM has never played on a Y2 under Y2Linux.

## VIDEO (hardware video decoder, video playback in Reborn): entry gap audit — 2026-11-12

**Boundary:** new hardware subsystem (the SoC's video decoder: power domain VDE, three clock gates, SMI larb1, one
interrupt) and a new product function (video playback). Owner request 2026-11-11 (plan, decisions) and 2026-11-12
("do the full thing, own driver, hardware acceleration"). Plan: [VIDEO-PLAYBACK-PLAN.md](../design/video-playback.md).
Register read-out: [video-decoder.md](../knowledge/video-decoder.md).

**Evidence (date, revision, origin, limits):** owner's player over USB network 2026-11-12, read-only:
kernel `6.18.56-y2linux-1.0.0-beta.9.3.22`, root `baseline-232-3-gbc043e92`; `/proc/iomem` has no `0x16000000`
region claimed; `pm_genpd_summary` lists `y2-dis` (on) and `y2-mfg` only; `clk_summary` has the MMSYS gates and
`mm_smi_common`, no VDEC gate; no `/dev/video*`, no `/dev/media*`; 926 MB RAM, 844 MB available. Stock
`y2_v3.2.0_FM-20260813` kernel and `libvcodecdrv.so` read with REA/Ghidra the same day (decoder base, interrupt,
clock ids, power-domain sequence, the complete H.264 register sequence). No decoder register has been read or
written on the player yet; nothing has been built.

| Area | State before | Plan / gap |
| --- | --- | --- |
| Power domain VDE (SPM `+0x210`) | NOT DECLARED; off since boot | third domain of the SPM provider, stock sequence; off whenever no video is open and across every sleep |
| Clocks | only the `VDEC_SEL` mux id exists | gates at `0x16000000` (VDEC, larb), `mm_smi_common` as the bus clock |
| Decoder registers `0x16020000`, hwirq 171 | NOT MAPPED | own driver (`y2-vdec`), one user at a time |
| M4U (IOMMU) | NOT BUILT; display runs on physical addresses | bring-up decides: plain physical addresses first; an IOMMU driver only if the hardware refuses them |
| Memory | no contiguous pool for video | contiguous frame, motion-vector and bitstream buffers; a reserved pool is a memory-scope change and is named in the plan before it is added |
| Userspace | FFmpeg 9.0.2 without video decoders or hardware paths | four software decoders plus our own hardware path; FFmpeg 9.0.2 has no V4L2 request path |
| Reborn | no video anywhere | library table, Videos, player, subtitles, skins (plan steps 5–9) |
| Sleep/idle | — | decoder closed and domain off before every suspend; deep idle while a video plays is measured, not assumed |
| Device checks | OWED | plan gates A (read-out complete), B (bit-exact I-frame), C (conformance, sleep/wake) |

**Gate decision:** Gate A is met for H.264 (the sequence is written down from open code; no closed code is needed
at run time); MPEG-4 Part 2 is not read out yet. Ready for source work, host builds and read-only device work.
Live register writes on the owner's player (plan step 2) are a separate step with the owner's go, and nothing is
installed until the plan's gates pass. Not a release authorization; publishing stays a later owner decision.

### VIDEO addendum: MPEG-4 Part 2 on the same decoder — 2026-11-12

**Boundary:** a second codec on the hardware subsystem audited above; no new power domain, clock, interrupt or
memory pool. Owner request 2026-11-12 ("do it all", after the list of optimisations).

**Evidence:** owner's player, test build 245 (kernel `6.18.56-y2linux-1.0.0-beta.9.3.24`), same day. The stock
MPEG-4 sequence (chip type 6) was read out of `libvcodecdrv.so` and `libvcodec_utility.so` and run on the player
through the bench (`vdec-lab`, the driver's register file in userspace over debugfs): I, P and B pictures,
quarter sample, MPEG quantiser matrices decode with the hardware's own inverse transform (one or two levels from
FFmpeg in about 1 % of the samples). Limits found: the stock path shows a deblocked copy (we take the picture
from motion compensation instead); B pictures of interlaced streams are wrong in some macroblocks; a video
packet header in front of a skipped B macroblock is missed (worked around by cutting such headers out). Details:
[video-decoder.md](../knowledge/video-decoder.md#mpeg-4-part-2-read-out-and-brought-up-2026-11-12).

**One incident:** a debugging sweep that read every register offset of the decoder blocks hung the player
until the watchdog reset it (boot reason 4). No data was written; the bench now reads only registers the stock
library reads.

| Area | State before | Now |
| --- | --- | --- |
| Driver | H.264 only | `Y2_VDEC_CODEC_MPEG4`, `Y2_VDEC_MPEG4_DECODE` (`kernel/platform/vdec-mpeg4.c`); side buffers sized as stock |
| FFmpeg | hardware path `h264_y2vdec` | plus `mpeg4_y2vdec`: progressive, no sprites, no data partitioning; the rest in software |
| Reborn | takes whatever FFmpeg offers | unchanged |
| Device checks | — | OWED on a build with the new kernel: hardware against software on files, films in Reborn, drain |

**Gate decision:** source work and an owner-only test build. Not a release authorization.

## RADIO-V2 (one radio daemon for Bluetooth and the shared core): entry audit — 2026-11-03

**Boundary:** architecture change of a hardware subsystem (Bluetooth control moves from five owners to one
daemon, `y2-radiod`; the sleep helper's radio steps and Wi-Fi power go through it). Owner request 2026-11-03:
"a complete new reimplementation built on reliability … without losing the codecs and bitrates", then "do the full
implementation in one step, build and install on my Y2". Plan: [BLUETOOTH-REIMPLEMENTATION-PLAN.md](../design/bluetooth.md).

**Evidence (date, revision, origin, limits):** Y2Linux b8e78d3f / Y2Reborn 6fd259c (Beta 9.2.16, baseline-207);
field reports 0400eb78 (583b7c23 58e1456e a74ed186), 5692dd73 (962aac6c 46fcbe24) and 11-01..03 others; ledger F64
(library emptied by a Bluetooth rollback, proven in code), F65 (wake reconnect race), F63 corrected (encoder ABR
shows the air-time shortfall). No hardware measurement was taken for this audit (the player was not reachable);
the plan's P0 measurements (air-time matrix, timing table, keep-alive, stock coex REA) are **not done** and the
first build uses the existing measured constants (page timeout 5.12 s, power-on ≈1.6 s warm, Start up to 6 s).

**Coverage:** kernel connectivity driver, firmware, BlueZ 5.87, BlueALSA 5.0.0 and its patches: kept (no field
failure starts there). Replaced: `y2-bt-reconnect`, `bluetooth-power`, the intent file and the operation/PCM locks,
the codec-uncertain marker, Reborn's D-Bus worker. Wi-Fi association (wpa_supplicant, Reborn's join/scan, the
F52/F53 heals) is **not** rewritten in this step (plan §7, P7); its power, the F60 restart and the wake order go
through the daemon.

**Readiness:** implementation ready; owner authorised build and install on the owner's player. Risks accepted by the
owner: no P0 measurements first, no v1/v2 switch on the device (rollback = the installer's kept previous package).
Hardware authorization covers the owner's player only; publishing is a separate decision.
