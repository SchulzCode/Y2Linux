# Y2Linux 1.0 Beta 9.3.80: apps for everyone

Release `1.0.0-beta.9.3.80`, Y2Reborn `1.0.0-beta.9.3.80`, kernel `6.18.56-y2linux-1.0.0-beta.9.3.80`, update
sequence 24800, root `2026.08-platform-v1.366`. GitHub release `baseline-343` (build 343). Previous release:
[Beta 9.3.79](Y2-LINUX-1.0-BETA-9.3.79.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **All your apps in two rows**: hold **Back** (the upper button of the wheel) for about a second on Home or in an app. The
  wheel goes through them, Select opens one. It looks like the skin you use. A new player shows Reborn, Get Apps and All
  Apps.
- **Get Apps**: an app store on the player. It has just opened and is **still empty**.
- **Apps are locked in**: an app gets the screen, the buttons and its own saved files. Sound, the internet, reading your
  files and vibration it has to ask for, and you see that before you install it. Up to Beta 9.3.79 an app could do
  everything on the player.
- **Smooth switching**: the last picture stays with moving dots until the next program is there, instead of a dark screen.
  Coming back from an app no longer shows Reborn's start screen or "Connected to a computer".
- **Make an app yourself**, in C or C++, and try it in a window on your computer:
  [the guide](../developer/APP-GUIDE.md) and [how to submit it](https://schulzcode.github.io/Y2Reborn/apps/submit.html).

## How it was tested

- The platform gate, the Reborn tests, the store's and the SDK's tests, and the release image tests passed.
- On the developer's player, with test builds 338 to 342 of the same code:
  - An app written to break out was refused everything it tried: the internal storage as a disk, other programs' files,
    settings, logs, the sound card, Power, grabbing the buttons, the internet, becoming root. It could see the names of
    some folders, not what is in them. An app that refuses to end was gone within seven seconds.
  - Three apps were opened and closed twelve times in a row; the screen never went dark. Holding the real button in an app
    brought the drawer.
  - With a store on a test server: the list, an app's page, download and install.
  - The player slept deeply and woke by its clock with the new kernel.
- With the release build itself (343), on the same player: installed over the air and healthy after the restart.
- **Not tested:** how an app sounds with headphones or the speaker, vibration, falling asleep while an app is open, a real
  submission through GitHub, and the drawer in skins other than Reborn's own on a player (they were looked at as pictures
  on a computer).

## Updating

Settings → System → Software Update → **Update Now**. Your music, playlists, settings, Wi-Fi networks and Bluetooth
pairings stay, and so do apps you installed. **Restore Previous System** (Settings → System → About, tap Version seven
times, then Diagnostics) goes back to the version you had.

## Known issues

- Everything listed for [Beta 9.3.79](Y2-LINUX-1.0-BETA-9.3.79.md#known-issues) still applies.
- Music stops while an app is open, and an app ends when you leave it.
- Apps can't use Bluetooth headphones or FM, and can't write to Internal Storage or the SD card.
- An app from before this version is locked in too, with every ordinary permission. If one relied on more, it stops
  working; its maker can update it.

## Technical appendix

- Program interface 2: users 20000 to 20999, no capabilities, `no_new_privs`, a seccomp filter, memory and process limits;
  files through the session with `openat2`; the volume set by the session. Kernel: `CONFIG_SECCOMP`,
  `CONFIG_SECCOMP_FILTER`. [PROGRAMS.md](../developer/PROGRAMS.md), [plan](../design/app-isolation.md).
- `y2-curtain` keeps the display between two programs; `Y2_SESSION_APPS` tells the home to open its apps.
- Store: `catalog.signed`, Ed25519, keys of its own; apps are built from reviewed source on the maintainer's computer
  ([APP-STORE.md](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/APP-STORE.md)).
- Images built from Linux `81a3712d`, Reborn `1a6515a0`.
