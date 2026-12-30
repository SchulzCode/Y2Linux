# What makes a good app

Status: since 2026-12-30. The standard for apps in the store, and good advice for any other. [Make an app](APP-GUIDE.md)
explains the SDK; this page says what we look for when we read your code.

**The goal: somebody who has never met you installs the app and uses it within two minutes, without a computer and
without reading instructions.** An app that only works with your server, your account or your files is a fine project,
but not one for the store.

## 1. Made for everybody

- **Nothing of yours in it.** No address, account, key or list of yours, also not as a default. A field for a server starts
  empty.
- **Build for the kind of service, not for one.** If your app loads audiobooks from server A, somebody will ask for server B
  next week. You don't have to support B now, but adding it should mean one new file (see [below](#one-file-for-each-service)).
- **Give it a general id and name before the first release:** `audiobook-sync`, not the name of one server. The id is the
  app's folder and its saved files for good, so changing it later separates people from their downloads and logins.
- **Use what people already run.** A standard that many servers speak (OpenSubsonic, WebDAV, RSS, OPDS) reaches more people
  than an API of your own. An app that needs a server only you wrote reaches almost nobody.
- **Only services whose terms allow what the app does.** A box to tick "I have permission" doesn't change the terms. Apps that
  take music or videos from streaming services are not accepted.

## 2. Easy to set up

- **Everything on the player.** No file to write on a computer first, no developer account to open, no key to create.
- **Ask for as little as possible.** Writing with the wheel is slow. Accept `192.168.1.20` and find out the rest: `https`,
  then `http`, then the usual port. Require no special path.
- **Servers at home often have no `https`.** Allow `http` for private addresses, and say that the login is then sent
  unencrypted. Never switch off the check of a certificate.
- **Try the login at once,** and say what is wrong in words people can act on: "Wrong password", not "Error 401".
- **Keep a token, not the password.** Send a login only to the server it was entered for.
- **Good defaults.** The app is useful before anybody opens its settings, and has few of them.

## 3. At home on the player

- **Use the SDK's pages** (`y2_menu`, `y2_message`, `y2_confirm`, `y2_enter_text`, `y2_choose_storage`, `y2_working`). People know
  them, and they get better with the SDK. Draw your own only for what they can't show. If one lacks something,
  [tell us](https://github.com/SchulzCode/Y2Linux/issues/new/choose) instead of copying it.
- **Buttons mean what they mean everywhere:** the wheel moves, Select opens, Back goes one page back.
- **Leave playing to Reborn.** An app that brings music puts it into the library with the `music` permission. A second player
  is a lot of code, uses more battery and can't use Bluetooth headphones.
- **Only the permissions you use.** `files` to read one setup file is too much: ask on the player instead.
- **Ask before deleting,** and let Back stop anything that takes longer than a second.

## 4. Clean code

A person reads every line before an app is accepted. Code that is easy to read gets in sooner.

- **Short.** The best line is the one the SDK already has. Use `y2_request`, `y2_music_load`, `y2json.h` and `y2_picture`; don't load
  libcurl or other libraries of the player yourself, because they can change with any update.
- **It builds with `y2app build` alone:** no script that downloads or patches something first. Think twice before adding a large
  library for a small feature. If you need one, put its unchanged source into a folder `vendor`, and write down its version, where it is
  from and what you changed.
- **One file, one job:** pages, service, download. A function does one thing and is named for it; when it no longer fits on a
  screen, split it.
- **Names in plain English,** no abbreviations, no code left over from trying things out.
- **Comments say why,** not what the next line does.
- **Don't trust what comes from outside.** A server's answer can be too long, empty or wrong. Check sizes and ids before they
  become part of a path or an address, use `snprintf`, and look at what every call returns.
- **No secrets in logs,** and none in the source.
- **Wait with `y2_wait`,** and draw only when something changed and `y2_lit` is true.

### One file for each service

The pages, the queue and the download never see an address or a JSON field of the service. They work with plain structs, and
each service fills them in:

```c
typedef struct { char id[101], title[192], author[192]; } book;

typedef struct {
    const char *id, *name;                                    /* "audiobookshelf", "Audiobookshelf" */
    const char *(*login)(y2_program *, account *, const char *user, const char *secret);   /* NULL, or what is wrong */
    int (*books)(y2_program *, const account *, const char *search, int page, book **);
    int (*parts)(y2_program *, const account *, const book *, part **);
} service;

static const service *const services[] = {&audiobookshelf};   /* the next one: one file and one name here */
```

A quick test: search your code for the service's name and its JSON fields. They should be in its own file and nowhere else.
[`sdk/music-sync`](../../sdk/music-sync) goes half the way: `server.c` has the login and the requests, but `main.c` and `sync.c` still
read Subsonic's fields. Go the whole way in an app of your own.

## 5. Tried when things go wrong

`y2app sim` is enough for most of it:

- Wi-Fi off, a wrong address, a wrong password, a server that stops in the middle.
- An empty list, a list with thousands of entries, very long titles, titles in Greek or Japanese.
- No SD card, and a full one (`--card missing`, `--card full`).
- Holding Back in the middle of everything, then opening the app again.
- The screen off while it works.

Then once on a real player. Say in the form what you tried there.

## What is checked by itself

`y2app check` looks through your source for the points above that a program can see: addresses in the code, an id that names one
service, permissions nobody uses, a service's fields in several files, libraries loaded past the SDK, very long functions.
The store runs the same check and writes the hints into your issue and for the person who reads your code. They are hints: a search can be
wrong, and none of them refuses an app. The rules are in [`sdk/app_standard.py`](../../sdk/app_standard.py).

## Before you submit

- [ ] A stranger can set it up on the player alone, with their own server or account.
- [ ] No address, account or key of mine is in it.
- [ ] The id and the name are general enough to keep for good.
- [ ] What belongs to one service is in one file.
- [ ] It uses the SDK's pages and functions where they exist, and builds with `y2app build` alone.
- [ ] Every permission is used, and I can say for what.
- [ ] I tried it without Wi-Fi, with a wrong login and with a full card.
- [ ] `y2app check` finds nothing, or I can say why its hints don't fit.
