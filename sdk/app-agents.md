# Instructions for AI tools working on this app

This is an app for Y2Linux, a music player with a 480 x 360 screen, a wheel and a few buttons. It is written in C or C++ with the Y2Linux SDK. A person
reads every line before the app gets into the store, so short and clear code wins.

## Read first

In a copy of https://github.com/SchulzCode/Y2Linux:

- `docs/developer/APP-STANDARD.md`: what makes a good app, and what is sent back
- `docs/developer/APP-RECIPES.md`: tried code for settings, servers, errors, lists and downloads
- `docs/developer/APP-GUIDE.md`: the SDK, its limits, and what doesn't work
- `docs/developer/SYNC-APPS.md` and `sdk/music-sync`: only for an app that brings files from a server

## Rules

- Use only functions that are in `sdk/c/y2program.h`, `y2ui.h`, `y2reborn.h`, `y2phone.h` and `y2json.h`. Look them up there. If one is missing, say so: never invent one,
  and don't load libraries of the player.
- Use the SDK's pages and the recipes before you write your own.
- The app is for everybody: no address, account or key in the code, and everything is set up on the player.
- What belongs to one service is in one file, behind a small interface of plain structs.
- One file, one job. A function fits on a screen. Comments say why, not what.
- Handle every error, in words the owner can act on. `Y2_MUST_END` goes back to `main` from every page.
- Ask only for permissions in `manifest.json` that the app uses.
- Wait with `y2_wait`, never with `sleep` or an empty loop.
- Change only what was asked for. No code for later, and nothing left over from trying things out.

## After each change

```sh
y2app check .
y2app sim . --shots build/pictures
```

Read the hints, look at the pictures, and say honestly what you did not try. Only a person can try the app on a real player.
