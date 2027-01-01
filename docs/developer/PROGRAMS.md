# Writing a program for Y2Linux

> **Source-contract scope.** How a program is packed, installed, started and ended (program interfaces 1 to 5). The
> design and its reasons: [programs](../design/programs.md), [app isolation](../design/app-isolation.md). Code: `platform/crates/y2p-contract/src/programs.rs`,
> `platform/crates/y2-platform/src/commands/session/`.

Reborn is one program on Y2Linux, and yours is another. An **app** is opened from the home and ends again; a **home**
starts with the player and can replace Reborn. One program is in front at a time and has the screen, the buttons and
the sound to itself.

**Want to make an app? [Make an app](APP-GUIDE.md) is the guide.** This page is the contract underneath, for other
languages, for homes, and for the curious. The owner's side: [Apps](../APPS.md).

Interface 1 is in Beta 9.3.76 and later. Interface 2 (permissions, isolation) is in Beta 9.3.80 and later, interface 3 (`music`) in Beta 10.1, interface 4 (`buttons`) in Beta 10.3. Interface 5 (`listening`) is in Beta 10.4.10 and later, interface 6 (`video`, the battery) in Beta 10.5.

## Install it

1. Make a folder with the program and its `manifest.json`, and copy it into **Apps** on Internal Storage or the SD
   card: `Apps/hello/hello`, `Apps/hello/manifest.json`.
2. On the player: hold **Back** on Home, choose it, **Install** (in the launcher: **Install Hello**).

The player copies the folder to its own storage (at most 128 MB and 2 000 files). A new version installs over the
old one and keeps what the program saved; Remove deletes both. From a shell:

```sh
y2-platform app list
y2-platform app install --from /media/sd/Apps/hello
y2-platform app open --id hello
y2-platform app close
y2-platform app remove --id hello
y2-platform app home --id launcher     # starts with the player from now on; --id reborn goes back
```

## manifest.json

```json
{ "schema": 1, "id": "hello", "name": "Hello", "version": "2", "api": 2, "role": "app", "exec": "hello",
  "permissions": ["sound"] }
```

| Field | Meaning |
|---|---|
| `schema`, `api` | Use `schema` 1 and `api` 2 for a standard app. The `music` permission requires `api` 3, `listening` requires 5, `video` requires 6. Older players reject unsupported API versions. |
| `id` | Lowercase letters, digits, `-` and `.`. Its folder and its data keep this name. |
| `name`, `version`, `description` | What the player shows; `description` may be left out. |
| `role` | `app` or `home`. |
| `exec`, `args` | The program inside its folder, and its arguments (may be left out). |
| `permissions` | Since interface 2: `sound`, `network`, `files`, `vibration`, `full_access`; since interface 3: `music`; since interface 5: `listening`, which is refused together with `network`; since interface 6: `video`. May be left out. |
| `buttons` | Since interface 4, for an app: `game` gives it every button, also Back held ([below](#an-app-with-every-button)). Left out or `standard`: holding Back leaves it. |

`icon.png` beside the manifest, a square PNG of 80 to 512 pixels and at most 256 KB, is its picture.

An unknown field is refused, so a typing mistake shows at once. `default`, `power`, `control`, `splash_handoff`,
`directories` and `logs` are for programs of the image.

## Who a program runs as

| Manifest | Runs |
|---|---|
| An app with `api` 2 to 5 | Isolated, with the permissions it names |
| An app with `api` 1 | Isolated, with `sound`, `network`, `files` and `vibration` |
| `full_access` (`api` 2 to 5), or a home with `api` 1 | As root, with everything. A home needs it: it installs and opens programs. Never in the store. |

An isolated app has a user of its own, no capabilities and no way to get any (`no_new_privs`), a system call filter,
and limits on memory, processes and open files. It is in the groups of the devices it may open:

| | |
|---|---|
| Always | `/dev/dri/*`; the input devices of the wheel and the buttons, without the one with Power, and without grabbing them |
| `sound` | The sound card to play: `plughw:0,0`. Its mixer can be read, not set |
| `vibration` | The motor's input device |
| `network` | Internet sockets; without it the kernel refuses them |

It can't enter `/media`, `/run/y2` or the folders of `/data` that are not its own. When it ends, every process of its user
ends with it. A player whose kernel has no filter refuses to open it (`isolation_unavailable`): it never runs without.

A program that is no user of the SDK has to know one thing more: without the `network` permission, `socket` works for Unix
sockets only.

## What a program is given

Its folder is the working directory. `Y2_PROGRAM_DATA` (also `HOME`) is the folder for its own files,
`Y2_PROGRAM_ID` its id and `Y2_SESSION_SOCKET` the session socket. An isolated app gets `TMPDIR` in its own folder, and
nothing else of the player's environment. What it writes to stderr is kept in
`/data/logs/session/<id>/startup-last.jsonl`. An app that leaves less than 32 MB on the player's own storage is ended.

## The session socket

JSON lines over a Unix stream socket. The SDK does all of this.

| Direction | Line | Meaning |
|---|---|---|
| program | `{"op":"ready"}` | The first picture is on the screen. **A home must say it within 30 seconds**, or Reborn takes over. |
| player | `{"event":"screen_off"}` | Release the display (`DRM_IOCTL_MODE_SETCRTC` with no buffer) and stop drawing. |
| program | `{"op":"screen_is_off"}` | It has. |
| player | `{"event":"screen_on"}` | Show the picture again. |
| player | `{"event":"menu"}` | Power was held in an app with `"buttons": "game"`: show your menu. |
| program | `{"op":"menu_taken"}` | It will. Without this line within 1.5 seconds the player takes the app for hung and leaves it. |
| program | `{"op":"keep_awake","on":true}` | Dark, but do not sleep: it plays or copies something. |
| program | `{"op":"keep_lit","on":true}` | Keep the screen on without a button press. Say it again at least every 90 seconds. Ends by itself on a low battery (15 %) and after three hours without a button. Since 1.0 Beta 10.6. |
| program | `{"op":"close"}` | End me and go home. Better than ending by itself: the last picture stays on until Reborn has drawn (`y2_close` does it). |

With permissions, each answered with one line; ask them on a connection of their own (at most four at a time):

| Line | Needs | Answer |
|---|---|---|
| `{"op":"file","path":"sd/Books/a.txt"}` | `files` | `{"ok":true}` and with it a descriptor (`SCM_RIGHTS`), read only. `internal/…` or `sd/…`; a folder's can be listed |
| `{"op":"listening"}` | `listening` | `{"ok":true}` and with it a descriptor, read only, of [what was played](#what-was-played); `no_history` when there is none |
| `{"op":"sound"}` | `sound` | The output that fits now is on: `{"ok":true,"volume":40,"output":"headphones"}`, or `"speaker"` (it plays the left channel), or `null`. Ask again every few seconds: the headphones may have been plugged in or out |
| `{"op":"sound_off"}` | `sound` | The amplifier rests |
| `{"op":"volume","change":5}` | `sound` | The same as `sound`; from 0 to 100 |
| `{"op":"music_storages"}` | `music` or `video` | `{"ok":true,"storages":[{"name":"internal","free":1,"total":2},{"name":"sd",…}]}`: those that are there, bytes; `problem` when nothing can be added now |
| `{"op":"music_add","path":"sd/A/1.mp3","size":9}` | `music` | A stream socket to send the file into, as below; `size` may be left out |
| `{"op":"music_list","path":"sd"}` | `music` | A stream socket with a line `{"file":"sd/A/1.mp3","size":9}` for each file the app added, and `{"ok":true}` last; without that line it is not whole |
| `{"op":"music_remove","path":"sd/A/1.mp3"}` | `music` | Done, with the folders it left empty |
| `video_add`, `video_list`, `video_remove` | `video` | As with music, in the app's folder for videos |
| `{"op":"battery"}` | | `{"ok":true,"percent":71,"charging":false}`; `percent` is `null` when it isn't known |

Otherwise `{"ok":false,"reason":"not_allowed"}`, `"busy"`, `"no_such_file"` or `"no_such_storage"`. An isolated app can ask
nothing about other programs or the player.

**Music.** The player writes the files, in `App Music/<id>` on the storage; no app gets a file it can write there. Into the
socket of `music_add` goes each piece as its length (32 bits, little endian, at most 1 MiB) and its bytes, then the length 0:
the whole file was sent. The answer is one line, `{"ok":true}` once the file is on the storage under its name, or a reason:
`no_space` (the player keeps 64 MB free on Internal Storage and 16 MB on the card), `not_whole` (nothing, or not `size`),
`stalled` (nothing for 60 seconds), `too_large`, `storage_failed`. Closing the socket before that gives the file up. A name
has 1 to 200 bytes, no `<>:"\|?*` or control characters, and neither starts with a dot or space nor ends with one
(`bad_name`); at most five folders deep. The kinds are Reborn's music, `jpg`, `jpeg`, `png`, `lrc`, `m3u` and `m3u8`
(`not_music`). Videos go to `App Videos/<id>`: `mp4`, `m4v`, `mov`, `mkv`, `webm`, `avi`, subtitles (`srt`, `ass`, `ssa`, `vtt`), `jpg`,
`jpeg` and `png` (`not_video`). The SD card is writable only while something is added or removed, and `card_has_errors`,
`card_being_checked` or `media_operation_in_progress` say why it can't be. One request at a time (`busy`). The files stay
when the app is removed.

### What was played

Reborn writes a copy of its history to `/run/y2/listening` when it ends for an app with `listening`, the song that was playing
included, and deletes it when it starts again; another home can do the same. An app can't open that file itself. Text in UTF-8, a line each, fields divided by one tab:

```
y2-listening	1	ZONE	RECORDING
song	ARTIST	TITLE	ALBUM	ALBUM ARTIST	GENRE	PATH	YEAR	SECONDS
play	SONG	AT	ZONE	HEARD	END
end
```

| Field | Meaning |
|---|---|
| `1` | The version of this format |
| `ZONE` | Seconds the local time is ahead of UTC: now in the first line, when it was played in a `play` |
| `RECORDING` | 1 while **Learn from What I Play** is on, or 0 |
| `PATH` | As for `file`; empty when the song isn't on the player now, or its name has control characters |
| `YEAR`, `SECONDS` | 0 when not known |
| `SONG` | Which `song` line, from 0. Every one a `play` names stands before it |
| `AT` | When it began, seconds since 1970, UTC; 0 when the player didn't know the time. The lines go by it, oldest first |
| `HEARD` | Seconds that were really heard |
| `END` | 1 finished, 2 another song was wanted, 0 and every other number says nothing about the song |

Songs that were never played have a `song` line and no `play`. Without `end` the copy is not whole. Ignore fields after the last one
here, and lines that begin with another word: a newer player may add them. Hearts, playlists, the wishlist, where a song was played
from and plays taken from Last.fm are not in it.

**SIGTERM means: end now.** Save, close the display and exit; after five seconds the player ends the program.

The player owns Power, the idle screen, sleep, low battery and shutdown, and holding Back (0.8 s) leaves an app. Do not act
on Power.

### An app with every button

A game may need Back as a direction that is held. With `"api": 4, "buttons": "game"` the player leaves Back alone, and holding
Power for one second asks the app for its menu. **The app must have a menu then, with a way to leave**: the owner has no other
one. A short press of Power still turns the screen off, and three seconds turn the player off, as everywhere.

 With full access, everything else about the player comes from `y2-platform` as JSON ([inventory](../../platform/CONTRACT.md)).

## The player's own devices

For programs with full access:

`/run/y2/hardware/` holds links with the same names on every player, so a program names no chip. A device the player
does not have has no link.

| Link | What it is |
|---|---|
| `headphone-switch`, `headphone-state` | The jack's input device (`SW_HEADPHONE_INSERT`); `state=-1` until it was read once |
| `dac-hold` | Write 1 to keep the headphone DAC powered, 0 to let it rest |
| `vibration` | The motor's force-feedback input device |
| `fm`, `fm-firmware-*` | The tuner (`power`, `frequency`, `signal`, `scan`, `state`); each firmware link points at a file the owner must bring |

The display, the buttons and the sound card are found the usual Linux way (DRM, evdev, ALSA).

## When a program fails

An app that ends returns to the home. A home that ends three times within a minute each, or shows nothing for 30
seconds, is replaced by Reborn until the owner chooses it again (since Beta 9.3.81) or the next start. The 30 seconds
end with `{"op":"ready"}`, not with a picture: a home that draws but never says it is replaced too. Holding Back while the player starts also starts Reborn, and an
update always confirms itself with Reborn first. No program can lock its owner out of the player.

## An image without Reborn

```sh
python3 tools/production/build.py --without-reborn --public --output out/platform-build
```

builds the platform alone, without a Y2Reborn checkout beside it: the launcher (`BR2_PACKAGE_Y2_HOME`) takes Reborn's
place as the only home. `release.py` and its signed packages are the Reborn edition; another edition signs its own.
To ship your own home, install it with a file in
`/usr/share/y2linux/programs/` that says `"default": true`.
