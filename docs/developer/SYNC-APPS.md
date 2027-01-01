# Sync apps: music and videos from a server onto the player

Status: music **since Beta 10.1** (`"api": 3`), videos **since Beta 10.5** (`"api": 6`). Tested on one player. Music Sync is an SDK example;
Media Sync, in the store, does both.

An app can bring music from a server or service onto the player. Reborn needs no change for it: the app loads the files,
and when it is left they are in the library like any others. This page is for people who want to make such an app. Read
[Make an app](APP-GUIDE.md) and [What makes a good app](APP-STANDARD.md) first.

## Is it in Media Sync already?

[Media Sync](https://github.com/SchulzCode/Y2Reborn/tree/main/community-apps/media-sync) is our own app for several servers of
different kinds: Jellyfin, Navidrome and others that speak Subsonic. **If your service has playlists, artists and albums, or movies and shows, add it
there** instead of making an app: one file in `services/`, one line in `services.c`, and a small server in
`tools/apps/tests/test_media_sync.py`, where the same tests run for every service. Ask first in an issue.

## Start from the example

[`sdk/music-sync`](../../sdk/music-sync) is a whole app: it logs in to a Subsonic or OpenSubsonic server (Navidrome, Gonic,
Airsonic, Ampache, Nextcloud Music and others), lets the owner choose playlists and starred music, and keeps the player the
same as that choice. You may copy it (MIT).

```sh
python3 sdk/music-sync/server.py ~/Music --user me --password secret     # a small server from a folder
y2app sim sdk/music-sync                                                 # the app in a window: 127.0.0.1:4533
```

| File | What it does | For another service |
|---|---|---|
| `main.c` | The pages: login, what, where, sync | Name your service in `kind`, and the app in `manifest.json` |
| `service.h` | What the app needs from a server, in plain structs | Keep it; add a field when your service needs one |
| `subsonic.c` | Everything about Subsonic: login, lists, songs, addresses | **Write one like it** |
| `sync.c` | What is wanted, compare, remove, load | Stays as it is |
| `server.py` | The server to try it with, with bad days | Write the like for your service: it makes testing easy |

**Keep that line.** The pages and the sync see no address and no JSON, so a second service is one more file, and a page to choose it
([why](APP-STANDARD.md#one-file-for-each-service)).

## What the player does for you

- **One folder for your app** on each storage: `App Music/<id>`. You name files `sd/Artist/Album/01 Song.flac` or
  `internal/…`; other music can't be read, changed or deleted. Videos have a folder like it, `App Videos/<id>`, and the permission `video`.
- **Reborn marks what is there** with a small cloud, and Song Info names your app.
- **Transfers use temporary files.** Y2Linux moves each file into place once the transfer finishes.
  The [device tests](../validation/Y2-LINUX-1.0-BETA-10.1.md#how-it-was-tested) covered interrupted Wi-Fi
  and closing the app mid-transfer. **Exit the app before removing the SD card.** Pulling the card during
  a sync hasn’t been tested on hardware.
- **It checks** the free space, the card's state and the kind of file. `y2_music_problem(errno)` has the words for the owner.
- **Reborn looks for new, changed and deleted songs** each time an app is left. Playlists (`m3u8`) with paths relative to
  themselves work too: `../Artist/Album/01 Song.flac`.

What it doesn't do: sync in the background. An app works while it is open, also with the screen off
(`y2_keep_awake`), and no music plays meanwhile.

## What makes a good one, and what the store looks for

[The standard for all apps](APP-STANDARD.md) comes first. For a sync app these matter most:

1. **It is for everybody.** No address, account or key of yours in the code. The owner names the server or logs in on the
   player.
2. **Easy to set up.** Ask for as little as possible: writing with the wheel is slow. Take `192.168.1.20` and find out the
   rest. **Try the login at once**, and say what is wrong in words the owner can act on.
3. **Keep no password.** Save the token the server gives you. If a service only has passwords, say so on the page. If it can approve a
   device with a short code (Jellyfin's Quick Connect, for example), use that: nobody has to write a password with the wheel.
4. **The owner chooses where to save** (`y2_choose_storage`), with the free space in view, and can change it later.
5. **Ask before you delete**, with how many and how much. Cancel is the first answer. Delete nothing when a list of the
   server did not come whole: an error must never look like an empty list.
6. **Load only what is missing or changed**, and go on after a break where it stopped.
7. **Show what happens,** and let Back stop it at any time. Return `false` from `go_on` for that.
   A server that converts a song can stop early, and the load still ends like a good one: a song of half its length. Compare how
   long it plays with what the server says, with `y2_music_load_checked`.
   For videos that is the rule, not the exception: most have to be converted, and a converter that dies leaves a film that plays
   and ends early. [`mp4.c`](https://github.com/SchulzCode/Y2Reborn/blob/main/community-apps/media-sync/mp4.c) in Media Sync checks one while it loads.
8. **One bad song is not the end;** a full or missing storage is. Say at the end how many did not come.
9. **Say in the form which servers it talks to** and what it sends there. Only services whose terms allow downloads by
   such an app, and only what the owner may have: no apps that take music from streaming services or get around a
   protection.

## Try the bad days

```sh
y2app sim my-app --card full            # or missing, damaged
python3 sdk/music-sync/server.py ~/Music --password secret --break-after 500     # every second file ends early
```

`--slow` and `--error` are there too. Stop the server in the middle of a sync, leave the app in the middle, start it again.
`tests/test_sdk_music.py` does all of this with the example.

Files of the simulator are in `build/sim/files`. On a player: `y2app install my-app --to` your card.
