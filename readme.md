# Y2Linux

**An open platform for the Innioasis Y2.** Y2Linux replaces the player's stock Android with a small, fast Linux system
of its own: the kernel and drivers, sleep and battery, Bluetooth and Wi-Fi, storage, sound and updates. Programs run on
top of it. The first one is **[Reborn](https://github.com/SchulzCode/Y2Reborn)**, the music player you see when you
switch the Y2 on. Next to it you can install **apps** from a store on the player, and with the **SDK** in this repository
you can make your own.

<p align="center">
  <img src="docs/images/reborn-hero.png" alt="Reborn on the Y2: the Home screen, Now Playing with its progress wave, and Cover Flow" width="100%">
</p>

> **Current version: Y2Linux 1.0 Beta 10.1** (29 December 2026), a public beta. New: apps may add music, the way to sync
> apps. New since Beta 10: the app drawer and the first two apps in the store, a gallery of skins, Settings in two halves,
> and videos, audiobooks and podcasts that browse like music.
> **[Download it from the releases page](https://github.com/SchulzCode/Y2Linux/releases/latest)** and follow the
> [install guide](docs/INSTALL.md). It is still a beta: read [Known issues](#known-issues) first.

## How it fits together

```text
┌──────────────────────┬──────────────────────┬──────────────────────┐
│ Reborn               │ Apps                 │ Start screens        │
│ the music player,    │ from the store or    │ in place of Reborn,  │
│ comes with Y2Linux   │ your own             │ if you want one      │
│  └ skins: its looks  │                      │                      │
├──────────────────────┴──────────────────────┴──────────────────────┤
│ SDK and program interface                                          │
│ screen, wheel and buttons, sound, internet, files, music, vibration│
├────────────────────────────────────────────────────────────────────┤
│ Y2Linux, the platform                                              │
│ power and sleep, Bluetooth, Wi-Fi, storage, updates, permissions   │
│ Linux 6.18 with drivers for the Y2                                 │
├────────────────────────────────────────────────────────────────────┤
│ Innioasis Y2                                                       │
└────────────────────────────────────────────────────────────────────┘
```

| | What it is | Where it lives |
| --- | --- | --- |
| **Y2Linux** | The platform. It runs the hardware, keeps itself up to date over Wi-Fi, and starts, isolates and ends programs. | This repository |
| **SDK** | How a program talks to the platform: a C library, the tool `y2app`, a simulator for your computer, and examples. | [`sdk/`](sdk) in this repository |
| **Reborn** | The music player on top of Y2Linux, and its normal start screen. | [Y2Reborn](https://github.com/SchulzCode/Y2Reborn) |
| **Apps** | Programs people make with the SDK. Each runs by itself, with only the permissions you saw before installing it. | [App store](https://schulzcode.github.io/Y2Reborn/apps/), or a folder on your SD card |
| **Skins** | Looks for Reborn. Pictures, fonts and a text file, no program. | [Skin store](https://schulzcode.github.io/Y2Reborn/skins/) |

Reborn and Y2Linux are released together, under one version number.

## Install

You need the **Innioasis Y2 firmware package v3.2.0 or 3.2.8** in every case: the player takes its Wi-Fi and Bluetooth
firmware from it, and it is your way back to stock. Copy the music on Internal Storage to a computer first.

- **The easy way:** the community's [Innioasis Updater CE](https://innioasis.app/guide.html#download-updater) for Windows,
  macOS and Linux. Choose **Y2**, then **Reborn (Y2Linux)**, and follow it.
- **By hand:** SP Flash Tool v5.2032 and the first-install package of the
  [latest release](https://github.com/SchulzCode/Y2Linux/releases/latest).

Then copy `system.img` from the Innioasis package into the player's **Firmware** folder over USB, and copy your music.
Every step: **[Install guide](docs/INSTALL.md)**. After that the player updates itself over Wi-Fi (Settings → System →
Software Update). Each update checks itself and goes back on its own if it fails
([how updates work](docs/RECOVERY-AND-UPDATES.md)).

## What you get

**The music player.** Cover Flow, live search, playlists and Up Next; gapless playback, an equalizer and headphone
profiles; Bluetooth with SBC, AAC and LDAC; internet radio, FM on Y2s that receive it, audiobooks, podcasts, videos, lyrics
and Last.fm. Everything it does is in [Reborn's readme](https://github.com/SchulzCode/Y2Reborn#what-it-does).

**The platform under it.**
- Deep sleep when the screen turns off, and awake again with Power in about half a second.
- Your music over USB from Windows, macOS and Linux at about 30 MB/s, or without a cable with
  [Wi-Fi Share](docs/WIFI-SHARE.md). Internal Storage and an SD card (FAT32, exFAT or ext4), which the player can repair.
- FLAC, ALAC, MP3, AAC, Opus, Ogg Vorbis, WAV, AIFF, APE and WavPack, and films decoded by the Y2's own video chip
  ([Videos](docs/VIDEO.md)).
- **Restore Previous System** brings back the version you had, with your data kept.
- Optional [error reports](docs/ERROR-REPORTS.md) with personal data removed. No account, no tracking.

<p align="center">
  <img src="docs/images/reborn-settings.png" alt="Settings with its panel, the Sound page and the Skins gallery" width="100%">
  <br><em>Settings, Sound and the Skins gallery</em>
</p>

Guides: [Storage](docs/STORAGE.md) · [Buttons](docs/BUTTONS.md) · [Headphone output](docs/HEADPHONE-OUTPUT.md) ·
[FM radio](docs/FM-RADIO.md) · [Audiobooks](docs/AUDIOBOOKS.md) · [Last.fm](docs/LASTFM.md) · [Apps](docs/APPS.md)

## Apps and the store

<p align="center">
  <img src="docs/images/reborn-apps.png" alt="The app drawer, Get Apps and the game Pinwork" width="100%">
  <br><em>The app drawer, Get Apps and Pinwork</em>
</p>

**On the player.** Hold **Back** on Home for your apps. **Get Apps** is the [store](https://schulzcode.github.io/Y2Reborn/apps/):
choose an app, read what it may use, press Install. Its first two are **Pinwork**, a game about music boxes, and
**Cartridge**, which plays your own Game Boy games. Hold **Back** in an app to leave it, hold **Select** on one to update, move or
remove it. The full guide: [Apps](docs/APPS.md).

**What protects you.** An app is a user of its own on the system. It gets the screen and the buttons, and beyond that only
what it asked for: sound, the internet, *reading* your files, vibration, or adding music to a folder of its own. It can't change your music, see your settings
or passwords, or look into other apps. In the store, a person has read the source of every app, and it is built from that source.

## Make an app

An app is a small C or C++ program. You write and try it on your computer (Linux, or Windows with WSL); a player is only
needed at the end.

```sh
sudo apt install git python3 gcc libsdl2-dev pkg-config gcc-arm-linux-gnueabihf
git clone --depth 1 https://github.com/SchulzCode/Y2Linux
export PATH="$PATH:$PWD/Y2Linux/sdk"

y2app new "My App"      # a folder with an app that already works
y2app sim my-app        # opens it in a window
y2app check my-app      # finds most of what the store would send back
```

**[The app guide](docs/developer/APP-GUIDE.md)** goes from there to the finished app. The SDK has:

- drawing, pictures, text in several sizes and fonts of your own; ready-made menus, messages, questions and writing with the wheel;
- sound, from one steady stream to 16 sounds at once for a game, web requests, reading files, vibration, and saving;
- loading music from a server onto the player, for [sync apps](docs/developer/SYNC-APPS.md);
- five [examples](sdk) to copy from and a complete start screen; and for other languages, the
  [protocol underneath](docs/developer/PROGRAMS.md).

**The SDK keeps growing.** It gets more functions over time. The library is built into your app, so an app that is
finished goes on working, and you get what is new when you build it again. Missing something?
[Say so in an issue](https://github.com/SchulzCode/Y2Linux/issues/new/choose).

### From your computer into the store

1. **Publish the source** in a public repository on GitHub, GitLab or Codeberg.
2. **Fill in the [form](https://github.com/SchulzCode/Y2Reborn/issues/new?template=11-app.yml)**: the repository, the licence and why the
   app needs its permissions. [Submit an app](https://schulzcode.github.io/Y2Reborn/apps/submit.html) explains each step.
3. **It is checked by itself**: built, run in the simulator, its pictures taken. What to fix is answered in the same issue.
4. **A person reads the code** and accepts it, or says why not.
5. **It is built once more** from the source that was read, signed, and appears under Get Apps on every player.

A new version goes the same way. Your app stays yours, in your repository and under your licence. The rules and what
protects players: [The app store](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/APP-STORE.md).

## Take part

| You want to … | Do this | Needs approval first? |
| --- | --- | --- |
| make an **app** | [App guide](docs/developer/APP-GUIDE.md), then the [form](https://schulzcode.github.io/Y2Reborn/apps/submit.html) | No |
| make a **start screen** | [Homes](docs/developer/PROGRAMS.md), with `sdk/launcher` as the example. You share it yourself: the store takes apps only | No |
| make a **skin** | [Skin guide](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/skins.md), then [submit it](https://schulzcode.github.io/Y2Reborn/skins/submit.html) | No |
| report a **problem** | An [issue](https://github.com/SchulzCode/Y2Linux/issues/new/choose), and an error report from the player (Settings → System → Error Reports) | No |
| suggest something for the **SDK** or the platform | An [issue](https://github.com/SchulzCode/Y2Linux/issues/new/choose) that says what you want to build with it | No |
| change the **code** of Y2Linux, the SDK or Reborn | [How to contribute](CONTRIBUTING.md): an approved issue, then one small pull request | Yes |

Until 1.0 the code of the platform and of Reborn gets fixes and improvements to what is there
([feature baseline](docs/FEATURE-BASELINE.md)). New ideas have a place that needs no waiting: an app.

## Known issues

- **Tested hardware.** One hardware revision has been tested closely (see [Supported hardware](#supported-hardware));
  both screen types the Y2 ships with (GC9503V and ST7701S) are supported.
- **Apps:** music stops while an app is open, an app ends when you leave it, and apps can't use Bluetooth headphones or FM.
- **Battery life in sleep** is about 2 mA overnight on the developer's player (estimated from the battery voltage);
  stock is about 1.3 mA.
- **Some players turned off by themselves during playback.** The cause is not found yet. If yours does, start it
  again and send an error report.
- **Bluetooth after a long pause:** with AirPods Pro, a pause longer than about 20 seconds drops the connection once;
  they reconnect within seconds, but pressing play during those 20 seconds can stay silent until they are back.
- **The speaker** uses the same volume as the headphones; its loudest step is the stock speaker's. Start low the
  first time.
- **Radio:** stations that stream only in HLS (such as the BBC) don't play yet.
- **SD card as a USB stick** is experimental and tried with Linux only so far; switch it off if Windows or macOS has trouble with it.
- **Going back to stock** doesn't restore the old storage format: copy your music off first; stock Android then has
  to format that storage ([Storage](docs/STORAGE.md)).

If something doesn't work, please [open an issue](https://github.com/SchulzCode/Y2Linux/issues) and send an error
report (Settings → System → Error Reports). The full technical list is in the
[current platform state](docs/CURRENT_PLATFORM_STATE.md), and every release has a plain-language report in
[docs/validation](docs/DOCUMENTATION_CATALOG.md).

## Supported hardware

The Innioasis Y2 (board `eastaeon82_wet_kk`, MediaTek MT6582, 7.8 GB eMMC) as shipped with Innioasis firmware
**v3.2.0 FM (2026-08-13)**. Y2Linux replaces Android on the internal storage and leaves the bootloaders,
calibration and factory partitions untouched. A Y2 with a different board, storage size or partition table is
**not supported** until someone verifies it; please report your player's details in an issue.

## Build and develop

| | 1.0 Beta 10.1 (Baseline 353) |
| --- | --- |
| Git tag (both repositories) | `baseline-353` (previous: `baseline-351`); the GitHub release carries the first-install images, the signed over-the-air update and the GPL sources |
| Release / kernel | `1.0.0-beta.10.1` / `6.18.56-y2linux-1.0.0-beta.10.1` (Linux 6.18 long-term line) |
| Root filesystem | `2026.08-platform-v1.374` (Buildroot 2026.08) |
| Platform | `y2-platform` (Rust 1.99): the battery, sleep, Wi-Fi, Bluetooth, storage, update, USB, program and report services; no Python on the player |
| Program interface | 3 (2 still works) |
| Player | Y2Reborn 1.0.0-beta.10.1 (Rust 1.99, OpenGL ES on the Mali-400 GPU through DRM + Lima, FFmpeg, SQLite) |
| Bluetooth codecs | SBC, AAC (fdk-aac-free) and LDAC |
| Main components | GCC 15.3 / glibc 2.44, Mesa 26.2.4, FFmpeg 9.0.2, BlueZ 5.87, OpenSSL 4.0.3 |
| Images built from | Y2Linux `136305ea`, Y2Reborn `ede93e0b` ([Beta 10.1 report](docs/validation/Y2-LINUX-1.0-BETA-10.1.md); every earlier release report is listed in the [documentation catalog](docs/DOCUMENTATION_CATALOG.md)) |

- **[Build from source](docs/BUILDING.md)**: host setup, the build, the first-install package and releases.
- **[Developing for Y2Linux](docs/developer/README.md)**: the platform's own interfaces, for more than an app.
- **[Coding standard](docs/CODING-STANDARD.md)** for the platform and Reborn; `tools/development/platform-gate.sh`
  must print `GATE OK` before every commit.
- Documentation starts at [docs/README.md](docs/README.md).

| Path | Contents |
| --- | --- |
| `kernel/` | Kernel configuration, device tree, platform drivers (`kernel/platform`, `kernel/usb`, `kernel/audio`) and the overlay patches applied to Linux 6.18 (`kernel/patches`) |
| `buildroot/` | Buildroot external tree: defconfig, board overlays, local packages (Reborn, connectivity, MTP, updater) |
| `initramfs/` | Boot-time rescue and handover to the internal root filesystem |
| `platform/` | `y2-platform`, the on-device platform service and CLI (Rust; [CONTRACT.md](platform/CONTRACT.md)) |
| `sdk/` | The SDK for apps: `y2app`, the C library with its simulator, four example apps and a complete start screen (`launcher`) |
| `tools/build/` | Locked, network-isolated kernel build environment (bubblewrap) |
| `tools/production/` | Production build, packaging, validation and releases |
| `tools/host/` | Tools for the owner's or a tester's computer (transfer, diagnostics, qualification, audio fixtures) |
| `tools/connectivity/` | Wi-Fi/Bluetooth services and stock firmware provisioning |
| `tests/` | Host and container test suites (`tools/production/tests.sh`) |
| `docs/` | Documentation |

## Licence

Each source file carries its own SPDX licence identifier; the kernel drivers and patches are GPL-2.0, and Y2Reborn
is MIT. Each release carries the corresponding sources of the packages in its images (Buildroot legal-info and the
Linux archive). The proprietary MediaTek radio firmware is **not** in this repository or in any image: each player
takes it from its owner's copy of the Innioasis firmware package
([why](docs/INSTALL.md#why-the-innioasis-package)).

This project is not affiliated with Innioasis or MediaTek. Flashing replaces the stock system; you do it at your
own risk.
