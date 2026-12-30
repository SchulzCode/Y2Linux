# Sync apps: music from a server onto the player

Status: **since Beta 10.1** (`"api": 3`). Tested on one player. Music Sync is an SDK example. There’s no sync app in the store yet.

An app can bring music from a server or service onto the player. Reborn needs no change for it: the app loads the files,
and when it is left they are in the library like any others. This page is for people who want to make such an app. Read
[Make an app](APP-GUIDE.md) and [What makes a good app](APP-STANDARD.md) first.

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
| `main.c` | The pages: login, what, where, sync | Change what can be chosen |
| `server.c` | Login and questions to the server | **Replace it** |
| `sync.c` | What is wanted, compare, remove, load | The song's fields in `want_song`; the rest can stay |
| `server.py` | The server to try it with, with bad days | Write the like for your service: it makes testing easy |

**What to do better than the example.** It speaks one kind of server, so `main.c` and `sync.c` read Subsonic's fields too. In an app of your own, let the file
for the service turn every answer into plain structs, and keep addresses and JSON out of the pages and the sync:
[one file for each service](APP-STANDARD.md#one-file-for-each-service). Another service is then one more file.

## What the player does for you

- **One folder for your app** on each storage: `App Music/<id>`. You name files `sd/Artist/Album/01 Song.flac` or
  `internal/…`; other music can't be read, changed or deleted.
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
