# Music Sync: an example of a sync app

Brings playlists and starred music from your own Subsonic or OpenSubsonic server onto the player, and keeps them the same.
Made to be copied: [Sync apps](../../docs/developer/SYNC-APPS.md) explains how it is built and what to change for another
kind of server.

```sh
python3 server.py ~/Music --user me --password secret     # a small server to try it with
../y2app sim .                                            # address 127.0.0.1:4533
```

- **How it is split:** `main.c` has the pages, `sync.c` the sync, `service.h` what they need from a server, and `subsonic.c` is the only file that
  knows Subsonic. Another kind of server is one more file like it.
- **Server:** address, user and password, tried at once. The password is not kept, only the token made of it. With an empty
  user the password is taken as an API key. Without `http://` the app tries `https`, `http` and Navidrome's port 4533.
  Use `https` outside your home: with `http` others in the same network can see the token and the music.
- **What to sync:** starred songs and albums, and any playlist.
- **Save location:** Internal Storage or the SD card. After a change the next sync offers to remove what is at the old place.
- **Audio format:** Original, or MP3 with 320, 192 or 128 kbit/s if your server can convert. Kinds the player can't play always
  come as MP3 320.
- What is not chosen any more is deleted only when you say so, and only from this app's folder. To remove everything, turn
  all lists off and sync.
