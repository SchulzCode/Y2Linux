# Make an app

> **Source-contract scope.** Interface 2 is supported from Beta 9.3.80. Interface 3 adds the `music` permission in Beta 10.1, interface 4 `"buttons": "game"` in Beta 10.3, interface 6 the `video` permission in Beta 10.5. The tool:
> [`sdk/y2app`](../../sdk/y2app). The library: [`sdk/c`](../../sdk/c). What happens underneath:
> [Programs on Y2Linux](PROGRAMS.md).

An app is a small C or C++ program. It has the screen (480 × 360), the wheel and the buttons to itself, and with
permissions also sound, the internet, the music and books on the player, and the motor. You write and try it on your
computer; a player is only needed at the end.

**Read [What makes a good app](APP-STANDARD.md) before you plan yours.** It says what gets an app into the store, and what is
sent back most often. The [recipes](APP-RECIPES.md) have code to copy for settings, servers, errors and downloads.

## 1. Get the tools

Linux, or Windows with WSL. On Debian and Ubuntu:

```sh
sudo apt install git python3 gcc libsdl2-dev pkg-config gcc-arm-linux-gnueabihf
git clone --depth 1 https://github.com/SchulzCode/Y2Linux
export PATH="$PATH:$PWD/Y2Linux/sdk"
```

Another compiler for the player: `Y2_CC=/path/to/arm-…-gnueabihf-gcc`.

## 2. An app in a minute

```sh
y2app new "My App"
y2app sim my-app
```

The first line makes the folder `my-app` with an app that works. The second opens it in a window:

| On the player | In the window |
|---|---|
| Wheel | Up and down, or the mouse wheel |
| Select | Enter |
| Back (hold: leave) | Esc |
| Previous, Next, Play | Left, Right, Space |
| Volume (at the side) | Page Up, Page Down |
| Power (screen off and on) | F1 |

`AGENTS.md` and `CLAUDE.md` in the folder tell AI tools how to work on the app; delete them if you use none.

Change `main.c`, run `y2app sim` again. Mistakes with memory stop the app there and say in which line, before they
become a crash on a player.

## 3. How an app is built up

```c
#include "y2program.h"

int main(void) {
    y2_program *p = y2_open();
    if (!p) return 1;
    draw(p);                              /* yours: y2_fill, y2_text, ..., then y2_present(p) */
    for (;;) {
        y2_event e = y2_wait(p, -1);      /* sleeps until something happens */
        if (e.kind == Y2_END) break;      /* the player wants the app to end: save, leave */
        if (e.kind == Y2_PRESSED) { /* e.button: Y2_SELECT, Y2_WHEEL_ON, ... */ }
        draw(p);
    }
    y2_close(p);
}
```

These rules matter:

- **On `Y2_END`, leave within five seconds.** After that the player ends the app.
- **A game that needs Back held** (as a direction) says `"api": 4, "buttons": "game"` in its manifest. Then all buttons are
  its own, and holding Power sends `Y2_MENU`: show a menu there, with a way to leave the app. In the window the arrow keys are
  the four buttons around Select, and F2 is Power held.
- **Wait with `y2_wait`, never with a loop or `sleep`.** An app that waits costs no battery. For a clock or an animation
  give it a time (`y2_wait(p, 1000)`), and stop the animation while `y2_lit(p)` is false.

Every function is explained in [`y2program.h`](../../sdk/c/y2program.h).

**Shapes and pictures.** `y2_line`, `y2_disc` and `y2_ring` have smooth edges, and `y2_shade` lets the picture below shine
through. Put PNG or JPEG files into the folder `assets`:

```c
size_t size;
int w, h;
char *file = y2_asset("ship.png", &size);
uint32_t *ship = file ? y2_picture(file, size, &w, &h) : NULL;
free(file);
if (ship) y2_image(p, 100, 80, w, h, ship);     /* y2_image_part: one of many in a larger picture */
```

Read a picture once and keep it, not for every frame. `y2_resize` makes a photo fit the screen.

**Text.** `y2_text_sized` has three sizes. For any other size, or for Chinese, Japanese or Korean, put a font that may be
passed on into `assets` and use `y2_font_open` and `y2_font_text`. Arabic, Hebrew and Indic scripts need more than a font
and don't come out right.

**Games.** Draw a frame, `y2_present`, then `y2_wait(p, 1)` until it says `Y2_NOTHING`, and measure the time between frames
with `y2_ms`. `y2_present` waits for the screen, so there is no need for a timer. The wheel sends at most about 33 steps
a second, and a fast turn has short gaps: ask for careful turning, not for speed.

## 4. Pages you don't have to draw

`#include "y2ui.h"` for the usual ones. Each draws, waits and comes back with the answer:

| | |
|---|---|
| `y2_menu` | A list to choose from; Previous and Next go a page at a time |
| `y2_message` | A text to read, scrolled by the wheel |
| `y2_confirm` | A question with Cancel |
| `y2_enter_text` | Writing with the wheel |
| `y2_choose_storage` | Internal Storage or the SD card, with the free space of each |
| `y2_phone_form` (`y2phone.h`) | A form on the owner's phone: the player shows a QR code. For addresses and passwords |
| `y2_working` | "Loading …", with or without a bar |

They answer `Y2_WENT_BACK` for Back and `Y2_MUST_END` when the app has to end. Colours: `y2_style`.

**Looking like Reborn.** Copy the two fonts of `sdk/fonts` (with their license `OpenSans-OFL.txt`) into your app: the fonts into
`assets`, the license beside your own. Then `#include "y2reborn.h"` and call `y2_reborn(p)` once after `y2_open`. All pages above
now have Reborn's text, colours and round shapes. For pages of your own there are

| | |
|---|---|
| `y2_halves_menu` | Rows with icons at the left, a card about the row in focus at the right, as in Reborn's settings |
| `y2_question` | A question with two answers of your choice |
| `y2_page`, `y2_write`, `y2_round`, `y2_round_image` | A title, text that ends with "…" where the room ends, round boxes and covers |
| `y2_tile`, `y2_bar`, `y2_button`, `y2_mark`, `y2_rail` | Icon tiles, progress, buttons, the round select mark, where a list is |

Keep to its rules: blue is for what is on or moving, never for the row in focus; one line under a title at most. An app always has
Reborn's own look, whatever skin the owner uses. [Media Sync](https://github.com/SchulzCode/Y2Reborn/tree/main/community-apps/media-sync)
is an example.

## 5. Permissions

An app gets nothing beyond the screen and the buttons unless its `manifest.json` names it. The owner reads the list before
installing, so ask for what you use and nothing else.

| Permission | What it gives | Functions |
|---|---|---|
| `sound` | Playing sound, and its volume | `y2_sound_open`, `y2_sound_write`, `y2_play`, `y2_volume` |
| `network` | The internet, while Wi-Fi is on | `y2_fetch`, `y2_request`, or sockets of your own |
| `files` | **Reading** Internal Storage and the SD card | `y2_open_file`, `y2_list` |
| `vibration` | The motor | `y2_vibrate` |
| `music` (`"api": 3`) | Adding, listing and removing music in **its own folder**, on Internal Storage and the SD card | `y2_music_load`, `y2_music_load_checked`, `y2_music_add`, `y2_music_list`, `y2_music_remove` |
| `video` (`"api": 6`) | The same with videos, their subtitles and pictures, in a folder of its own | `y2_video_load`, `y2_video_add`, `y2_video_list`, `y2_video_remove` |
| `listening` (`"api": 5`) | **Reading** which songs there are and what was played. Not together with `network` | `y2_listening_read` |

The app's own files need none: `y2_save` and `y2_load`. They stay when the app is updated and go when it is removed.

An app is a user of its own on the player. It can't read other apps, the player's settings or passwords, can't change
music or videos outside its own folders, can't use Bluetooth, and can't start or stop anything. It cannot do more by trying: a call it may not make
fails with `EACCES` or `EPERM`, and very few end the app.

**Sound.** `y2_sound_write` takes what fits, about 0.2 seconds, and returns how much that was. Fill it, then
`y2_wait(p, 40)`, and so on. It returns -1 when the headphones were pulled out: stop then. The player sets the
output and has a ceiling on the volume. Playing with the screen off works; the player stays awake while sound is open, so
close it when the app is paused.

The volume buttons at the side are the app's too: `Y2_VOLUME_UP` and `Y2_VOLUME_DOWN` change nothing by themselves.

For a game use `y2_play` instead: up to 16 sounds over one another, each once or in a loop, more to the left or the right.
Call `y2_play_on` at least every 20 ms. A sound is heard about 0.1 s after `y2_play`. For music, `y2_play_in` begins a
note at an exact frame and `y2_play_clock` says which frame it is. Bluetooth headphones play nothing
from an app, so show or vibrate what matters as well.

A game that makes its sound itself keeps about 0.06 s ready with `y2_sound_waiting`: one piece for each picture stutters as soon
as a picture takes longer than the piece. Don't count the time of a sound in a `float`: it gets rough after some minutes.

**A game's round.** Take all events that wait, then move the game on, whatever came: a wheel turned fast sends so many that
a game which moves on only at `Y2_NOTHING` stands still. Pause when the screen goes dark.

**The screen** goes dark after the time in Settings → Display & Battery → Screen Off After without a button or the wheel. For something that is
watched, call `y2_keep_lit(p, true)` when it starts and `false` when it pauses or ends. Power still darkens the screen, and on a low
battery, or after three hours without a button, the player lets go by itself. Before 1.0 Beta 10.6 it has no effect, and every app's screen
goes dark after a minute.

```c
for (;;) {
    y2_event e = y2_wait(p, paused ? -1 : 10);
    for (; e.kind != Y2_NOTHING; e = y2_wait(p, 0)) {
        if (e.kind == Y2_END) return finish(p);
        button(e);
    }
    if (!y2_lit(p)) paused = true;
    if (!paused) { give_sound(); move_on(y2_ms()); }
    draw(p);
}
```

**The internet.** `y2_fetch` waits for the answer, so show `y2_working` before it. Wi-Fi is often off: say so and offer to
try again. Never put a secret key in an app; everyone can read it there.

`y2_request` sends something, with headers of your own: `y2_request(p, url, &(y2_ask){.data = text, .size = strlen(text)},
&body, &size)`. It never goes on to another address by itself, so what the owner wrote stays with the server you named.
`y2_url_text` makes a search word fit into an address. `y2json.h` reads the JSON most servers answer with.

**The phone.** `y2_phone_form` opens a small page on the owner's phone, over the same Wi-Fi, for as long as the QR code is on the
screen. It answers `Y2_WRITE_HERE` when the owner would rather use the wheel, and `Y2_NO_WIFI`: use `y2_enter_text` then. The
page is `http` and says so.

**The home network.** `y2_ask_nearby` asks all devices at once and hands over each answer, for servers that can be found this way.
In the simulator's scripts it asks nobody; `Y2_SIM_NEARBY` names a port of your PC to ask instead.

**Adding music.** `y2_music_load(p, url, NULL, "sd/Artist/Album/01 Song.flac", go_on, NULL)` loads a file of any size into
the app's folder `App Music/<id>`. It is there whole or not at all, and Reborn finds it when the app is left. An app that
syncs with a server is explained in [Sync apps](SYNC-APPS.md), with an example that works.

**Adding videos.** `y2_video_load` does the same in `App Videos/<id>`. `Film (2020).srt` and `Film (2020).jpg` beside `Film (2020).mp4`
are its subtitles and its picture. [What the player shows](../VIDEO.md): H.264 up to the screen's size is the safe choice, HEVC and AV1
don't play. Look at `y2_battery(p, &charging)` before work that takes an hour.

**What was played.** `y2_listening_read(p)` gives all songs with their tags and every play: when, how many seconds were heard, and
whether the song was finished or skipped. You read no tags and no `.scrobbler.log`. Show `y2_working` before it and read it once: it
can't change while your app is open.

- **Local time** is `at + zone`; each play has its own, so a journey stays right. `at` is 0 when the player didn't know the time.
- **No plays is normal:** the player is new, or `recording` is false (Settings > Music & Storage > Listening History). Say which.
- The history stays on the player, so an app with `listening` can't have `network`. Covers need `files`.
- A song that is gone keeps its plays and has an empty `path`. `artist` may be several, `"A;B"`.

[A recipe](APP-RECIPES.md#what-was-played-most) counts plays in a span of time.

## 6. manifest.json

```json
{
  "schema": 1,
  "id": "my-app",
  "name": "My App",
  "version": "1",
  "api": 2,
  "role": "app",
  "exec": "my-app",
  "description": "What it does, in a sentence.",
  "permissions": ["sound"]
}
```

`api` is the interface the app needs: 2, or 3 for the permission `music`, 4 for `"buttons": "game"`, 5 for `listening`, 6 for
`video` and `y2_battery`. An older player then says that it needs a newer
Y2Linux.

Keep `id` for good: it is the app's folder and its saved files. `version` is any short text. Pictures and other data go
into a folder `assets`; the app finds them there (`fopen("assets/…")`). A `LICENSE` file travels along too.

Put a picture named `icon.png` beside it: square, 80 to 512 pixels wide (160 is best), at most 256 KB. The player rounds
its corners. Without one the app shows the first letter of its name.

## 7. On a player

```sh
y2app install my-app --to /media/you/SDCARD
```

Then on the player: hold **Back** on Home, choose **My App**, **Install**, then open it. `y2app pack` makes a zip to give to others
instead; its `Apps` folder goes onto Internal Storage or the SD card.

If it ends by itself, the last lines it wrote to `stderr` are on the player in
`/data/logs/session/<id>/startup-last.jsonl`.

## 8. Examples to copy from

| | Shows |
|---|---|
| [hello](../../sdk/hello/hello.c) | The smallest app |
| [metronome](../../sdk/metronome/metronome.c) | Sound that goes on with the screen off, saving |
| [reader](../../sdk/reader/reader.c) | Files, lists, a long text |
| [news](../../sdk/news/news.c) | The internet, writing with the wheel |
| [music-sync](../../sdk/music-sync) | Music from a server: login, choosing, loading, removing; with a small server to try it |

`y2app sim reader --files FOLDER` uses `FOLDER/internal` and `FOLDER/sd` as the storages. For an app with `music` or `video` they are in
`build/sim/files` unless you say otherwise, and `--card full`, `missing` or `damaged` shows how it does without a good card.
`--battery 12` is an almost empty battery, `12+` one that charges.

An app with `listening` gets a made-up history, the same each time and ending yesterday. Its songs have paths but no files, so
`y2_open_file()` fails for them, as with a card that was taken out. Try `--listening empty` (a new player) and `--listening none` as
well, or give it a file in [the player's format](PROGRAMS.md#what-was-played).

## 9. Pictures without a window

`screenshots.txt` in the app's folder says what to press; `y2app sim my-app --shots pictures` runs it and writes PNGs:

```
wait 700
shot 1-start
wheel 3
select
wait 300
shot 2-list
end
```

Steps: `select`, `back`, `play`, `next`, `previous`, `louder`, `quieter`, `wheel N` (minus: back), `wait MS`, `shot NAME`, `dark`, `light`,
`hold NAME` and `let NAME` (a button that stays down), `menu` (Power held), `end`. The store takes its pictures this way too.

## 10. Into the store

Put the source into a public Git repository and fill in the
[form](https://github.com/SchulzCode/Y2Reborn/issues/new?template=11-app.yml). [Submit an app](https://schulzcode.github.io/Y2Reborn/apps/submit.html) explains
each field and has a list to go through before. Your app is built from that source, never from a program you send. What it has to keep to, and what happens then:
[The app store](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/APP-STORE.md).

Go through the [list](APP-STANDARD.md#before-you-submit) first. `y2app check` finds most of what the store would send back.

## Limits

| What | At most |
|---|---|
| Memory of the app | 512 MB; aim for far less, since the player has 1 GB for everything |
| Processes and threads, open files | 64, 512 |
| One file the app saves itself | 256 MB. An app that leaves less than 32 MB on the player's own storage is ended |
| An answer of `y2_fetch` and `y2_request` | 8 MB. `y2_music_load` has no such limit |
| Waiting for a server | 8 seconds to connect, 20 seconds without a byte. The two calls can't be stopped by a button meanwhile |
| A file from `assets`, a picture | 32 MB, 16 million pixels |
| Leaving after `Y2_END` | 5 seconds |
| The source, the package in the store | 400 files and 16 MB, 8 MB packed |
| Kinds of files the store takes | `.c .cc .cpp .h .hpp` and, in `assets`, pictures, sounds, fonts, texts and data. **Others are left out**, so a library with `.inc` files builds for you and not there |

## When something doesn't work

| What you see | Look at |
|---|---|
| It works in the simulator and not on the player | A permission missing in `manifest.json`, Wi-Fi off, or a file name in other letter case |
| A function returns -1 or `NULL` | `perror("…")` right after it. `EACCES`: the permission is missing in `manifest.json`. Wi-Fi that is off looks like a server that doesn't answer |
| What was changed last is lost after leaving | A page doesn't pass on `Y2_MUST_END`, so the player ended the app after five seconds. Save when something changes, not only at the end |
| The build has two `main` | Tests lie in the app's folder: [keep them outside](APP-RECIPES.md#logic-you-can-test-without-a-player) |
| It builds for you and not in the store | A file the store leaves out, or one that isn't pushed |
| The app is gone with no message | The last lines on `stderr`, see [above](#7-on-a-player) |

## What doesn't work

- **Text** in Arabic, Hebrew or Indic scripts, and emoji. The built-in letters are Latin, Greek and Cyrillic; Chinese,
  Japanese and Korean need a font in the app.
- **In the background:** an app ends when you leave it, and Reborn's music stops while it is open.
- **Bluetooth headphones, FM, and writing to the storages** outside the app's own music folder.
- **Python, JavaScript, .NET and Java:** the player has none of them. Rust, Go or Zig can speak the
  [session's protocol](PROGRAMS.md#the-session-socket) themselves, for apps you share on your own; the store builds C and C++.
