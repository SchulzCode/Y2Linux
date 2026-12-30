# What makes a good app

Status: since 2026-12-30. The standard for apps in the store, and good advice for any other. [Make an app](APP-GUIDE.md)
explains the SDK; this page says what we look for when we read your code.

**The goal: somebody who has never met you installs the app and uses it within two minutes, without a computer and
without reading instructions.** An app that only works with your server, your account or your files is a fine project,
but not one for the store.

## Before the first line of code

Apps are rarely sent back for bad code. More often a well made app does something the store can't take, or works only with the maker's own
server. Ten minutes here can save you weeks:

1. **Write one sentence:** who uses it, for what, with what they already have. "People with a Jellyfin server take films along" is an app.
   "A client for my server" isn't one for the store.
2. **Look whether it's there already:** in Reborn, in the [store](https://schulzcode.github.io/Y2Reborn/apps/), in the
   [issues](https://github.com/SchulzCode/Y2Reborn/issues?q=is%3Aissue), and in [what won't be built](../NOT-PLANNED.md).
3. **Look whether an app can do it:** the [limits](APP-GUIDE.md#limits) and [what doesn't work](APP-GUIDE.md#what-doesnt-work).
4. **Unsure, or more than a weekend of work? [Ask first](https://github.com/SchulzCode/Y2Linux/issues/new/choose),** with that sentence,
   the services it talks to and the permissions it needs. If the SDK lacks something, say what the app can't do today.
5. **Make the smallest version that is useful** and submit that. It is read sooner, and the next version is easy.

| Often sent back | Instead |
| --- | --- |
| A music or video player | Something Reborn doesn't do; put files into the library and let Reborn play them |
| Works only with the maker's server | A standard or a server many people run; the address starts empty |
| Named after one service, with its fields all over the code | A general id, and [one file for each service](#one-file-for-each-service) |
| Loads FFmpeg, libcurl or another library of the player | The SDK's functions, or the library's source in the app |
| Needs a file from a computer or a developer key | Everything on the player |
| Takes music or videos from a streaming service | What the owner has, from a service that allows it |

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

- **Readable at arm's length.** The screen is small: `Y2_NORMAL` for what matters, `Y2_SMALL` for notes, strong contrast, and nothing said by
  colour alone. Long titles are cut with `y2_text_fit`, not drawn over the edge.
- **Easy on the battery.** Nothing moves while nothing happens, and `y2_keep_awake` is on only while something is copied or played.

## 4. Honest with the owner

- **Collect nothing.** No statistics, no tracking, no "calling home", no advertising. The app contacts the servers its description names, and
  only for what the owner asked.
- **Say what is sent where,** in the description or on a page of the app, and in the form.
- **Keep what is private in the app's own files** (`y2_save`), and offer **Log Out**, which deletes the login.
- **Others' work with its licence.** Pictures, fonts, sounds and libraries need one that lets you pass them on. Put its text beside `manifest.json` as
  `LICENSE-<name>`: the store takes these along, but not licence files in deeper folders.

## 5. Clean code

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
- **Every way out cleans up:** `free` what you got, end `y2_keep_awake`, close the sound, and go home on `Y2_MUST_END` from every page.
- **Copy from the [recipes](APP-RECIPES.md):** settings, addresses, error words, long lists and downloads, tried already.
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

## 6. Tried when things go wrong

`y2app sim` is enough for most of it:

- Wi-Fi off, a wrong address, a wrong password, a server that stops in the middle.
- An empty list, a list with thousands of entries, very long titles, titles in Greek or Japanese.
- No SD card, and a full one (`--card missing`, `--card full`).
- Holding Back in the middle of everything, then opening the app again.
- The screen off while it works.

Then once on a real player. Say in the form what you tried there.

## If you use an AI tool

That's fine, and many apps begin that way. **You are the author:** you have read every line, can say why it is there, and answer questions about it
yourself. Say in the form that you used one. AI tools often invent functions the SDK doesn't have, write far more than is needed, and claim tests they
didn't run. Give yours this at the start (as `AGENTS.md` or `CLAUDE.md` in your repository, or as the first message):

```
This is an app for Y2Linux, a music player with a 480 x 360 screen, a wheel and a few buttons. It is written in C with the SDK.
- Read docs/developer/APP-STANDARD.md, APP-RECIPES.md and APP-GUIDE.md of https://github.com/SchulzCode/Y2Linux before you write code.
- Use only functions that are in sdk/c/y2program.h, y2ui.h and y2json.h. If one is missing, say so; never invent one, and don't load other libraries.
- Use the SDK's pages and the recipes before you write your own. Prefer the shortest code that is clear.
- No address, account or key in the code. What belongs to one service is in one file.
- One file, one job. Functions fit on a screen. Comments say why.
- Handle every error with words the owner can act on, and Y2_MUST_END on every page.
- After each change run `y2app check` and `y2app sim --shots pictures`, and look at the pictures. Say honestly what you did not try.
```

## After it is in the store

- **You look after it.** Watch the issues of your repository. If you stop, write it in the readme, so somebody else can go on.
- **A new version is the [form](https://github.com/SchulzCode/Y2Reborn/issues/new?template=11-app.yml) again,** from the same GitHub account, with the same `id`
  and a new `version`. Say what changed.
- **Old saved files must still work.** Install the old version, use it, then install the new one over it.
- **A new permission is a big step** for the owner, who is asked again. Add one only for something they would miss.
- **Something is unsafe?** Write at once in your app's issue. The store can take an app back until it is fixed.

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
- [ ] It collects nothing, and I named every server it talks to.
- [ ] Everything by others is listed with its licence.
- [ ] I have read every line myself, also what an AI tool wrote.
- [ ] I tried it without Wi-Fi, with a wrong login and with a full card.
- [ ] `y2app check` finds nothing, or I can say why its hints don't fit.
