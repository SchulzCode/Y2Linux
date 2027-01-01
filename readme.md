# Y2Linux

Y2Linux replaces the stock Android system on the **Innioasis Y2**. It boots straight into
[Reborn](https://github.com/SchulzCode/Y2Reborn), a music player built around the click wheel.
You can install games and tools from the app store or use the included SDK to write your own.

<p align="center">
  <img src="docs/images/reborn-hero.png" alt="Reborn on the Y2 showing Home, Now Playing and Cover Flow" width="100%">
</p>

**[Download Y2Linux](https://github.com/SchulzCode/Y2Linux/releases/latest)** ·
**[Installation guide](docs/INSTALL.md)** · **[Known issues](#known-issues)** ·
**[Explore Reborn](https://schulzcode.github.io/Y2Reborn/)** · **[Make an app](#make-an-app)**

**[1.0 Beta 10.6](docs/validation/Y2-LINUX-1.0-BETA-10.6.md)** (1 January 2027) makes the screen in apps follow your
settings, and lets an app keep it on while you watch something.

[Beta 10.5.1](docs/validation/Y2-LINUX-1.0-BETA-10.5.1.md) pauses a video when you leave it
with Back or Home.

[Beta 10.5](docs/validation/Y2-LINUX-1.0-BETA-10.5.md) lets apps bring movies and shows onto the player,
and marks what an app keeps there with a small cloud.

[Beta 10.4.10](docs/validation/Y2-LINUX-1.0-BETA-10.4.10.md) keeps Bluetooth music
playing while Wi-Fi turns on.

[Beta 10.4.7](docs/validation/Y2-LINUX-1.0-BETA-10.4.7.md) brought search,
categories and pictures to Get Apps.

[Beta 10.4.6](docs/validation/Y2-LINUX-1.0-BETA-10.4.6.md) finds covers the same way for
music, audiobooks, podcasts and videos.

[Beta 10.4.5](docs/validation/Y2-LINUX-1.0-BETA-10.4.5.md) has a new Lyrics page:
pick a line with the wheel and press Select to play from it.

[Beta 10.4.4](docs/validation/Y2-LINUX-1.0-BETA-10.4.4.md) fixes Recently Added, the switch for
the SD card as a USB drive, and the Lowercase skin.

[Beta 10.4.3](docs/validation/Y2-LINUX-1.0-BETA-10.4.3.md) finds lyrics online for songs that
bring none, when you turn it on.

[Beta 10.4.2](docs/validation/Y2-LINUX-1.0-BETA-10.4.2.md) makes error reports say more, so
faults are found sooner.

[Beta 10.4.1](docs/validation/Y2-LINUX-1.0-BETA-10.4.1.md) fixes a display fault at the
start that could leave the screen dark, freeze the player or undo an update.

[Beta 10.4](docs/validation/Y2-LINUX-1.0-BETA-10.4.md) makes mixes from your own music: open [For You](docs/FOR-YOU.md) in Music.

[Beta 10.3.2](docs/validation/Y2-LINUX-1.0-BETA-10.3.2.md) fixes copying folders to the player from a computer.

[Beta 10.3.1](docs/validation/Y2-LINUX-1.0-BETA-10.3.1.md) gives all settings with a list the
same clear layout, in every skin, and shows new skins as a gallery.

[Beta 10.3](docs/validation/Y2-LINUX-1.0-BETA-10.3.md) lets games use every button of
the player. The Game Boy app Cartridge 2 needs it: [see its controls](docs/CARTRIDGE.md).

[Beta 10.2.2](docs/validation/Y2-LINUX-1.0-BETA-10.2.2.md) has clearer texts everywhere on the player.

[Beta 10.2.1](docs/validation/Y2-LINUX-1.0-BETA-10.2.1.md) fixed problems you reported: deleting songs from the SD card, slow long audiobooks, skins, and the picture when the screen turns on.

[Beta 10.2](docs/validation/Y2-LINUX-1.0-BETA-10.2.md) brought a newer Linux and up-to-date libraries.

[Beta 10.1](docs/validation/Y2-LINUX-1.0-BETA-10.1.md) lets apps add music
to your library with your permission. Developers can try the [Music Sync example](sdk/music-sync)
with a server such as Navidrome. [Media Sync](docs/APPS.md#media-sync), for Jellyfin and Navidrome, is in the store.

[Beta 10](docs/validation/Y2-LINUX-1.0-BETA-10.md) introduced the app drawer, skin gallery and two-pane
Settings menu. Videos, audiobooks and podcasts now share the same browsing controls.

## Install

> **Before your first install**, check [which Y2 models are supported](#supported-hardware) and back up
> Internal Storage to a computer. Flashing erases Android and its app data. Keep the Innioasis Y2 firmware
> package **v3.2.0 or v3.2.8** for radio setup and recovery.

**Already using Y2Linux?** Connect to Wi-Fi and open **Settings → System → Software Update → Check for Updates**.
Choose **Update Now**. The update includes Reborn and preserves your music, settings, apps and pairings.
[How updates and recovery work](docs/RECOVERY-AND-UPDATES.md)

### First installation

1. **Choose an installer.** On Windows, macOS or Linux, open the community’s
   [Innioasis Updater CE](https://innioasis.app/guide.html#download-updater), select **Y2 → Reborn (Y2Linux)**
   and follow the [updater walkthrough](https://innioasis.app/guides/reborn-y2linux-y2.html).
   For a manual install on Windows or Linux, use SP Flash Tool v5.2032 and the
   [first-install ZIP](https://github.com/SchulzCode/Y2Linux/releases/latest). Follow the
   [installation guide](docs/INSTALL.md#install-from-the-release) to check the scatter file and all four partitions.
2. **Restart once** after Reborn first opens so Internal Storage has its full capacity. Hold **Power** and choose **Restart**.
3. **Set up wireless connections.** Reconnect over USB. Copy `system.img` from the unpacked Innioasis package
   into `Internal Storage/Firmware/`. The Y2 extracts the files it needs for Wi-Fi, Bluetooth and FM, then
   deletes its copy. Keep the original on your computer. [If the folder is missing or the file won’t fit](docs/INSTALL.md#install-from-the-release)
4. **Copy your music** to Internal Storage or an SD card. The [storage guide](docs/STORAGE.md) explains
   what happens to files left on the player during installation.

## How it fits together

Y2Linux and Reborn ship together under one version number. This repository contains the operating system,
drivers, system services and SDK. The player, website and community stores live in
[Y2Reborn](https://github.com/SchulzCode/Y2Reborn).

| Component | What it does |
| --- | --- |
| [Y2Linux](docs/developer/README.md) | Runs Linux 6.18 with Y2 drivers. Manages power, audio, storage, wireless connections, updates and app permissions. |
| [SDK](sdk) | Provides a C library, the `y2app` tool, a desktop simulator and examples for the screen, click wheel, buttons, sound, files, music transfers, networking and vibration. |
| [Reborn](https://github.com/SchulzCode/Y2Reborn#what-it-does) | Starts by default. Browse music, listen to radio and audiobooks, watch videos or open the app drawer. |
| [Apps](docs/APPS.md) | Run one at a time. Install them from the [store](https://schulzcode.github.io/Y2Reborn/apps/) or copy an app folder to Internal Storage or an SD card. Playing Game Boy games? See [Cartridge’s controls](docs/CARTRIDGE.md). |
| [Skins](https://schulzcode.github.io/Y2Reborn/skins/) | Change Reborn’s colours, layouts, images and fonts. A skin contains no executable code. |
| [Start screens](docs/APPS.md#start-with-something-other-than-reborn) | Replace Reborn at startup. Install one manually from a folder. The store accepts apps only. |

## What you get

<p align="center">
  <img src="docs/images/reborn-settings.png" alt="Reborn’s Settings, Sound and Skins screens" width="100%">
</p>

- **Music and playback** — Browse by folder or tag, flip through Cover Flow, search as you type and build a
  queue. Reborn supports gapless playback, playlists, lyrics, a five-band EQ and
  [headphone profiles](docs/HEADPHONE-OUTPUT.md). Bluetooth supports SBC, AAC and LDAC.
- **Media support** — Play FLAC, ALAC, MP3, AAC, Opus, Vorbis, WAV, AIFF, APE and WavPack, plus
  [hardware-decoded video](docs/VIDEO.md). There’s also internet radio, [FM on compatible units](docs/FM-RADIO.md),
  [audiobooks](docs/AUDIOBOOKS.md), podcasts and optional [Last.fm scrobbling](docs/LASTFM.md).
- **File transfers** — Use USB from Windows, macOS or Linux, or [Wi-Fi Share](docs/WIFI-SHARE.md) from a
  browser on a trusted network. USB transfers to Internal Storage ran at about 25–30 MB/s in testing. SD cards
  can use FAT32, exFAT or ext4. **Repair SD Card** can fix some filesystem errors.
- **Power and controls** — Music keeps playing with the screen off. When idle, the Y2 enters deep sleep.
  Press **Power** to wake it in about half a second. You can [remap the controls](docs/BUTTONS.md).
- **Recovery and privacy** — **Restore Previous System** keeps your data when you roll back
  a Y2Linux update, but resets the order of your apps.
  You don’t need an account to use the player. There’s no tracking, and [error reports](docs/ERROR-REPORTS.md) are optional.

## Apps and the store

<p align="center">
  <img src="docs/images/reborn-apps.png" alt="The app drawer, Get Apps and the music box game Pinwork" width="100%">
</p>

Connect to Wi-Fi and hold **Back** on Reborn’s Home screen to open the app drawer. Choose **Get Apps**. Pick an app, review its
permissions and select **Install**. The first two apps are **Pinwork**, a music box game, and **Cartridge**,
a Game Boy emulator. You supply the games.

| Control | What happens |
| --- | --- |
| Press **Select** | Open the highlighted app. Music stops while it runs. |
| Hold **Select** | Update, move or remove the app, or see its details. |
| Choose **Manage** | Update all apps or choose your start screen. |
| Hold **Back** inside an app | Close it and return to Reborn with your queue and playback position intact. |

Each store app runs under a separate user account. It can use the screen, buttons and its own saved data.
It needs permission for sound, vibration, internet access and reading your files. An app with both file
and network access could send files over the internet, so check the permissions before installing.

**What does “Can add music in its own folder” mean?** You choose Internal Storage or the SD card. The app can add, replace
and delete files only in its own folder under `App Music/`. When you leave the app, Reborn updates your
library. Removing the app leaves the music on your player.

Keep the app open while it syncs. You can turn the screen off, but music playback stops during the sync.
**Exit the app before removing the SD card.** Removing it mid-transfer hasn’t been tested on a Y2.

**Update first if you’re on Beta 9.3.76–9.3.79.** Those versions predate app isolation. Manually installed
programs that request full access also have broader privileges. [App permissions and installation](docs/APPS.md)

## Make an app

The software development kit (SDK) gives your app access to features Y2Linux already provides.
For example, if you’re building a game, the SDK tells you when someone turns the wheel and lets you
draw on the screen or play a sound. You can focus on the game itself.

Write your app in C or C++ and try it in the desktop simulator. On Debian or Ubuntu,
including under WSL with graphical app support, use these commands to open a starter project.

```sh
sudo apt install git python3 gcc libsdl2-dev pkg-config gcc-arm-linux-gnueabihf
git clone --depth 1 https://github.com/SchulzCode/Y2Linux
export PATH="$PATH:$PWD/Y2Linux/sdk"

y2app new "My App"
y2app sim my-app
```

Use **Up** and **Down** to turn the wheel, **Enter** to select and **Esc** to go back. Edit `my-app/main.c`
and run the simulator again. Run `y2app check my-app` to catch common submission problems.

The [app guide](docs/developer/APP-GUIDE.md) covers drawing, images, fonts, menus, text entry, files,
network requests, vibration and saved data. You can stream audio or mix up to 16 sounds at once.
As the SDK grows, you can rebuild your app to use new features. Existing interface 2 apps still work
on Beta 10.1. Pinwork opened successfully in the release test.

For a [sync app](docs/developer/SYNC-APPS.md), use `"api": 3` and request `music` in `manifest.json`.
Request `network` too if you connect to a server. The SDK provides a storage picker (`y2_choose_storage`)
and functions to transfer, list and remove files (`y2_music_*`). The player handles the writes and
Reborn picks up changes when you exit the app.

| Example | What to try |
| --- | --- |
| [Hello](sdk/hello) | Draw a screen and handle input |
| [Metronome](sdk/metronome) | Play sounds in time |
| [Reader](sdk/reader) | Browse files and lists |
| [News](sdk/news) | Make network requests |
| [Music Sync](sdk/music-sync) | Copy playlists and starred tracks from a Subsonic server, or try the included test server |
| [Launcher](sdk/launcher) | Build a replacement start screen |

In the [Beta 10.1 device test](docs/validation/Y2-LINUX-1.0-BETA-10.1.md#how-it-was-tested), Music Sync
resumed after a brief Wi-Fi interruption. All ten tracks appeared in Reborn after the app closed.

For other languages, see the [program interface](docs/developer/PROGRAMS.md).

### From your computer into the store

1. Publish your source on GitHub, GitLab or Codeberg.
2. [Submit your app](https://schulzcode.github.io/Y2Reborn/apps/submit.html) with the repository URL, licence
   and a short explanation of each permission.
3. Automated checks build the app, run it in the simulator and capture screenshots. Check the GitHub issue
   for feedback. A maintainer then reviews the source.
4. After approval, the maintainer rebuilds the app from the reviewed source, signs it and publishes it to
   the website and **Get Apps**. Follow the same process for updates. You keep your repository and licence.

[Store requirements and review process](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/APP-STORE.md)

## Take part

You can start an app, [make a skin](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/skins.md) or
build a start screen without prior approval. [Submit a skin](https://schulzcode.github.io/Y2Reborn/skins/submit.html)
to share it through the store. Distribute custom start screens yourself.

- [Report a system problem or suggest an SDK feature](https://github.com/SchulzCode/Y2Linux/issues/new/choose).
  Include steps to reproduce the problem or describe what you’d like to build.
- [Report a Reborn issue](https://github.com/SchulzCode/Y2Reborn/issues/new/choose) for player controls, browsing or playback.
- To change the platform, SDK or Reborn, [get an issue approved](CONTRIBUTING.md) before opening a small
  pull request. Until 1.0 the focus is on fixes and improvements to [existing features](docs/FEATURE-BASELINE.md).

## Known issues

- **Hardware coverage** — Most testing is on one Y2 revision. Both GC9503V and ST7701S displays are supported.
- **Apps** — Closing an app ends its session. Apps can’t play through Bluetooth headphones or use FM.
- **Music sync** — Removing a card mid-sync, filling an SD card and battery use during long transfers
  still need testing on hardware. The simulator can mimic a full, missing or damaged card.
- **Sleep current** — Overnight estimates on the developer’s Y2 were about 2 mA, compared with about
  1.3 mA on stock firmware. These estimates come from battery voltage. Some units draw more power in sleep
  than others. The cause is still unknown.
- **Unexpected shutdowns** — Some players have turned off during playback. The cause is still unknown.
  If this happens, restart and send an error report.
- **Bluetooth** — AirPods Pro can briefly disconnect after a pause of about 20 seconds. Playback may be
  silent until they reconnect.
- **Volume** — The speaker and headphones share one volume setting. Start low when switching outputs.
  The maximum speaker level matches stock firmware.
- **Internet radio** — HLS-only stations don’t play.
- **Sorting** — Reborn doesn’t yet use the full release date when ordering songs.
- **USB storage** — Exposing the SD card as a USB drive is experimental and has only been tested on Linux.
  Turn it off if Windows or macOS has trouble reading the card.
- **Returning to Android** — [Restoring the stock firmware](docs/INSTALL.md#going-back-to-stock) erases
  Y2Linux data. Android must reformat Internal Storage. Back up your files first. The project hasn’t tested
  a full stock restore.

For diagnostics, open **Settings → System → Error Reports**. See the
[current platform state](docs/CURRENT_PLATFORM_STATE.md) and [release reports](docs/DOCUMENTATION_CATALOG.md)
for test results and outstanding issues.

## Supported hardware

The tested Innioasis Y2 uses board `eastaeon82_wet_kk`, a MediaTek MT6582 and 7.8 GB of eMMC storage.
It shipped with Innioasis **v3.2.0 FM (13 August 2026)**. The installer leaves the bootloaders, calibration
and factory partitions intact. Other boards, storage sizes and partition layouts are unsupported until
verified. If yours differs, [report the hardware details](https://github.com/SchulzCode/Y2Linux/issues/new/choose)
before flashing.

## Build and develop

Start with the [build guide](docs/BUILDING.md) for host setup, first-install images and release packaging.
See the [developer guide](docs/developer/README.md) for system interfaces and the
[documentation index](docs/README.md) for the full set of guides. Follow the
[coding standard](docs/CODING-STANDARD.md) and check that `tools/development/platform-gate.sh` prints
`GATE OK` before committing.

| Component | 1.0 Beta 10.6 (Baseline 384) |
| --- | --- |
| Tag in both repositories | `baseline-384` (previously `baseline-383`) |
| Release and kernel | `1.0.0-beta.10.6` and `6.18.71-y2linux-1.0.0-beta.10.6` (Linux 6.18 LTS) |
| Root filesystem | `2026.08-platform-v1.404` (Buildroot 2026.08.3) |
| Platform | `y2-platform` (Rust 1.99) provides power, wireless, storage, USB, update, app and reporting services. No Python runtime on the Y2. |
| Program interface | 6, with support for apps from interface 2 on |
| Player | Y2Reborn 1.0.0-beta.10.6 (Rust 1.99, OpenGL ES on Mali-400 via DRM and Lima, FFmpeg, SQLite) |
| Bluetooth audio | SBC, AAC (fdk-aac-free) and LDAC |
| Toolchain and libraries | GCC 15.3, glibc 2.44, Mesa 26.2.8, FFmpeg 9.0.3, BlueZ 5.88, OpenSSL 4.0.4 |
| Image sources | Y2Linux `51e7416f` and Y2Reborn `a030e678` ([Beta 10.6 report](docs/validation/Y2-LINUX-1.0-BETA-10.6.md)) |

| Path | Contents |
| --- | --- |
| `kernel/` | Kernel configuration, device tree, Y2 drivers and Linux 6.18 patches |
| `buildroot/` | Buildroot configuration, board overlays and packages for Reborn, connectivity, MTP and updates |
| `initramfs/` | Boot recovery and handover to the root filesystem |
| `platform/` | On-device Rust service and CLI ([platform contract](platform/CONTRACT.md)) |
| `sdk/` | `y2app`, the C library, simulator, examples and launcher |
| `tools/build/` | Network-isolated kernel build environment using bubblewrap |
| `tools/production/` | Builds, packaging, validation and releases |
| `tools/host/` | File transfer, diagnostics, hardware tests and audio fixtures |
| `tools/connectivity/` | Wireless services and stock firmware provisioning |
| `tests/` | Host and container tests (`tools/production/tests.sh`) |
| `docs/` | User and developer guides, design notes and test reports |

## Licence

Check each file’s SPDX identifier for its licence. The kernel drivers and patches use GPL-2.0. Reborn uses MIT.
[Releases](https://github.com/SchulzCode/Y2Linux/releases) include first-install images, the signed update,
Buildroot legal-info and the Linux source archive. The proprietary MediaTek firmware comes from
[your copy of the Innioasis package](docs/INSTALL.md#why-the-innioasis-package) and is excluded from this repository and the images.

This independent project has no affiliation with Innioasis or MediaTek. You flash the player at your own risk.
