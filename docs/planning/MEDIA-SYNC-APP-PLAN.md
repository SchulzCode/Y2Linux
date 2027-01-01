# Media Sync: music and videos from your own servers, in one app

Status: accepted by the owner, 2027-01-01. Steps 1 to 3 are built: music and the new look, then movies and shows with 1.0 Beta 10.5. Checked against Y2Linux `fb89b7c2` and Y2Reborn `064e5296`
(1.0 Beta 10.4.7).

## Goal

Somebody with a Jellyfin, Navidrome or similar server installs one app from Get Apps, connects it with as little typing as possible,
and has chosen music and videos offline in Reborn. They can see in Reborn what came from a sync app. A new service is an app
update, not a system release.

## What changed from the first version

| The owner's wish | What it means |
| --- | --- |
| Music and videos in one app | New permission `video` in Y2Linux, so a system release. The app is called Media Sync |
| Simplest way to connect | Each service gets its own easiest way: find the server, approve a code, or fill in a form on the phone |
| New services are easy to add | One file and one line for each; the pages build themselves from what a service says it can do |
| A mark in Reborn | A small change in Reborn. It works for every sync app, not only this one |

## Connecting

| Service | What the owner does | Typing on the player |
| --- | --- | --- |
| **Jellyfin** | Choose the server found in the home network, approve the shown code in Jellyfin on the phone | None |
| **Navidrome and other Subsonic servers** | Scan the QR code, fill in address, user and password on the phone | None |
| **Plex** (later) | Enter the shown code at plex.tv/link, choose the server | None |
| **Emby** (later) | Like Subsonic | None |

**When the easy way doesn't work,** the app goes on to the next one by itself:

- Jellyfin not found (away from home, or in Docker with its usual network): write the address, by phone or wheel.
- Codes switched off on the Jellyfin server: user and password.
- No phone at hand: everything can be written with the wheel.

**The phone form.** The player shows a QR code; the phone opens a small page from the player in the same Wi-Fi. The page is there only
while the QR code is shown, and only for the link in it. Two ways to protect it:

| | For | Against |
| --- | --- | --- |
| `http` (proposed) | Opens at once | The password crosses the home Wi-Fi unencrypted, as with every server at home without `https`. The page says so |
| `https` with the player's own certificate | Encrypted | Every browser shows a large warning first; a large library in the app. Audiobook Sync does it this way |

It is built as a part of the SDK, so other apps can use it too.

**To try early on the player:** finding servers (a UDP broadcast) and receiving the phone's page. Apps may open sockets of their own, but
no app in the store does either yet.

## Pages

```text
Media Sync                     Home Jellyfin
  Sync Now        Last: 2 h ago  Sync This Server
  Home Jellyfin   412 songs      Playlists         3 chosen
  Navidrome       Not synced yet Artists, Albums   5 chosen
  Add Server                     Movies, Shows     (with step 5)
  Settings                       Account, Remove Server
```

- **Version 2 looks like Reborn:** rows at the left and a card about the row in focus at the right, covers when choosing and while it
  syncs. The look is in the SDK (`y2reborn.h`), so other apps can have it too.

- **Music:** playlists, favorites, artists, albums. A chosen artist includes albums added later.
- **Videos:** films and shows. For a show: all episodes, or only the next unwatched ones (3, 5 or 10).
- A server shows only what it has: no Videos for Navidrome.
- **Settings:** where to save, audio format, video quality. Good without being opened.

## Videos

The screen is 480×360, and the player can't show HEVC or AV1. So the app decides for each video:

| The file on the server | What is loaded |
| --- | --- |
| H.264 or Xvid, a sound format the player knows, and small | The original |
| Anything else | The server converts it: H.264 and AAC, 360 lines, about 1 Mbit/s. A two-hour film is then under 1 GB |

Text subtitles come along as `.srt`. Two things are open and get tried before the rest is built:

1. **Did a converted file arrive whole?** Its size isn't known beforehand. If the server's converter stops early, the app has to notice.
2. **Does Reborn seek properly** in a file converted this way?

Converting is as fast as the server is, which can be slow on a small one. Only services with videos get this; Jellyfin is the first.

## Y2Linux: the permission `video`

- Like `music`, with a folder of its own: `App Videos/<id>` on each storage, written by the session daemon and never by the app.
- Allowed kinds: what Reborn plays (`mp4 m4v mov mkv webm avi`), subtitles (`srt ass ssa vtt`) and pictures.
- A permission of its own, not a silent addition to `music`: the owner is told before installing.
- It is interface 6. Number 5 is taken by the `listening` permission, built but not released.
- Files over 4 GB don't fit on a FAT32 card: the app says so before loading.

The feature baseline says for Videos "no new sources, apps or import paths". The owner's wish of 2027-01-01 changes that line.

## Reborn: where a file comes from

Files of apps lie in `App Music/<id>` and `App Videos/<id>`. So Reborn can tell by the path alone: no tags are changed, the library
stays as it is, and music synced before the update gets its mark too.

| Where | What is shown |
| --- | --- |
| Song Info, and the same for videos | A line **Synced by: Media Sync** |
| Song and video lists | A small cloud icon at the end of the row |
| Albums, playlists, shows | The same icon when everything in it was synced |
| Now Playing | Nothing: it is full, and the skins design it |

- The name comes from the installed apps. If the app was removed: "Synced by an app".
- A file that the owner moves to another folder loses the mark. That is right: no sync will touch it any more.
- No new setting. The icon has to look right in every skin, so the previews of all shipped skins are checked.

## How a new service is added

Each service fills in one description, and everything else follows from it:

```c
const service jellyfin = {
    .id = "jellyfin", .name = "Jellyfin",
    .has = MUSIC | VIDEOS,
    .connect = {FIND_SERVER, APPROVE_CODE, PASSWORD},     /* easiest first */
    ...                                                   /* sign in, lists, files, sign out */
};
```

1. Write `services/<name>.c`, and add one line to the list of services.
2. Write its small test server. **The same tests run for every service:** wrong login, empty and huge lists, a server that stops.
3. Publish the app. The store offers the update; servers, choices and files stay as they are.

People can send a service as a pull request with only that file and its test. **Services that are loaded separately,
as plug-ins, are not proposed:** the store checks and signs whole apps, and an update does the same with less that can go wrong.

Changes to the example's `service.h`: headers with each download (Jellyfin wants its token there), the ways to connect, paged lists with a
search, and videos.

## Rules for several servers

- **A folder for each server,** for example `App Music/media-sync/<server>/Artist/Album/01 Song.flac`. Names such as `Audiobooks` and
  `Podcasts` are refused, because Reborn would move the music to those shelves.
- **Each server has its own selection, index and clean-up.** One that is off or answers with an error never makes songs look unwanted.
- **The same album on two servers is loaded twice.** Matching across servers goes wrong too easily.
- **About 15,000 songs in total:** the player lists 20,000 entries for each app and storage, folders and covers included.

## Not in this app

- **Audiobooks:** [Audiobook Sync](https://github.com/SchulzCode/Y2Reborn/issues/371) is submitted and covers Audiobookshelf and BookOrbit.
- **Sync in the background.** The app has to be open, the screen may be off, and Reborn's music stops meanwhile.
- **Streaming,** and services such as Spotify or YouTube.
- **Watched and played sent back to the server.** Apps can't read that from Reborn, and `listening` is refused together with `network`.
  So "next unwatched" goes by what the server knows.

## Steps

Version 2 of the app is the new look, without videos; the videos come with version 3.

| Step | Result | System release? |
| --- | --- | --- |
| 1. Try the unknowns | Finding servers, phone form, a converted video: each tried on the player | No |
| 2. Music | Several servers, Subsonic and Jellyfin, easy connecting. **Version 1 in the store**, runs on Beta 10.1 and later | No |
| 3. The mark | Song Info and icons in Reborn | Yes |
| 4. `video` permission | Y2Linux, SDK and simulator | Yes, the same one as step 3 |
| 5. Videos | Jellyfin films and shows. **Version 3 in the store**, needs that release | No |
| 6. Plex, then Emby | One file each | No |

Before step 6: whether downloads by other apps need Plex Pass or Emby Premiere has to be tried on real servers.

**Checks on the player:** both services with the screen off; Wi-Fi lost and back; Back and exit in the middle; library and marks
afterwards; a film of two hours; full SD card; SD card pulled during a sync (needs the owner); battery use of a long sync.

## Results, 2027-01-01

**Step 1, on the owner's player (build 379) and a temporary Jellyfin 12.4:** see the entry in [roadmap-gap-audit.md](roadmap-gap-audit.md).
Found on the way: Jellyfin keeps one sign-in for each device id, so every server added gets an id of its own.

**Step 2, on the player:** an album from the public Navidrome demo over Wi-Fi. Most of it ran with the screen off, and it went on by
itself after 7 s without Wi-Fi. Songs were in the library after leaving; removing the server with its music took all of it away.
An update of the app keeps its servers.

**In the simulator:** the same tests for both services, plus a real Jellyfin 12.4 (playlists, favorites, an artist, MP3, something deleted).

**Owed:** Jellyfin from the player itself with a code; the QR code scanned by a real phone; a large library; the SD card pulled during a
sync; a full SD card; battery use of a long sync.

**Version 2, on the player with the public Navidrome demo:** browsing playlists with covers, a sync of an album with the screen off for
half a minute, stopping and going on, the result and the start page. The app takes 11 MB of memory. An app learns neither the time zone
nor the battery, so there is no clock and no battery in its title line.

**Steps 3 to 5, in the simulator with a real Jellyfin 12.4 (version 3 of the app):** two films and the next three episodes of a show. HEVC
and large files came converted to 480×270, small H.264 as it was, each with its picture, text subtitles beside it. A second sync loaded
nothing. Two episodes marked as watched on the server: the app asked, removed both and brought the next two. With the converter killed
in the middle the film was not kept, and came whole the next time.

**Left out:** what was watched on the player is not reported to the server, because an app can't see it. Albums are marked when every
song in them is synced.

## Decisions

The owner accepted all four proposals on 2027-01-01.

| # | Question | Proposal |
| --- | --- | --- |
| 1 | Name and id? The id can't change later | **Media Sync**, `media-sync` |
| 2 | Music first, videos as an update? | Yes. Music needs no system release and doesn't have to wait |
| 3 | Phone form over `http`? | Yes, with the note on the page |
| 4 | Icon in lists, or only the line in Song Info? | Both |

Before step 2, [roadmap-gap-audit.md](roadmap-gap-audit.md) gets an entry: the one of 2026-12-29 says "no sync service of our own".
[FEATURE-BASELINE.md](../FEATURE-BASELINE.md) changes with step 4.
