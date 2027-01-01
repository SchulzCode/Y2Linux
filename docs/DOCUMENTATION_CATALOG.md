# Documentation catalog

Every page of this repository, checked by `python3 tools/development/check-docs.py`. For a guided start see the
[index](README.md). Removed pages are at the tag
[`docs-archive-2026-12`](https://github.com/SchulzCode/Y2Linux/tree/docs-archive-2026-12/docs).

## Entry

| Page | What it holds |
| --- | --- |
| [Y2Linux](../readme.md) | The front page |
| [Y2Linux documentation](README.md) | Start here |
| [Current Y2Linux platform state](CURRENT_PLATFORM_STATE.md) | What works, known problems, what is untested |
| [Changelog](CHANGELOG.md) | Every release in one line |
| [How the documentation is kept](KNOWLEDGE_BASE.md) | Where pages go, the archive, what counts as evidence |
| [Y2Linux complete document catalog](DOCUMENTATION_CATALOG.md) | This list |
| [Y2Linux working rules](../AGENTS.md) | Rules for agents working in this repository |
| [Y2Linux host test profiles](../tests/README.md) | The host tests |

## Guides for owners

| Page | What it holds |
| --- | --- |
| [Installing Y2Linux on the Innioasis Y2](INSTALL.md) | First installation, radio firmware, going back to stock |
| [Storage on the Y2](STORAGE.md) | Internal Storage, SD cards, copying, repair |
| [Wi-Fi Share: copying music without a cable](WIFI-SHARE.md) | Files from a browser |
| [Buttons: give every button the job you want](BUTTONS.md) | What each button does, and changing it |
| [Audiobooks](AUDIOBOOKS.md) | Places, chapters, speed, series |
| [Videos on the Y2](VIDEO.md) | Films: formats, folders, subtitles |
| [FM radio on the Y2](FM-RADIO.md) | FM on units that receive it |
| [Headphone output: level, equalizer profiles, DAC filter and measurement](HEADPHONE-OUTPUT.md) | Levels, profiles, filters, safe volume |
| [For You: mixes from what you play](FOR-YOU.md) | Mixes, suggestions, what is recorded and how to clear it |
| [Last.fm scrobbling](LASTFM.md) | Scrobbling |
| [Apps: other programs on your player](APPS.md) | Installing apps, permissions, start screens |
| [Cartridge: Game Boy games and their controls](CARTRIDGE.md) | Which button does what, leaving a game, why the buttons are as they are |
| [Battery: what is normal, and what to do about drain](BATTERY.md) | Normal use, fixed causes, testing and reporting drain |
| [Error reports](ERROR-REPORTS.md) | What a report holds and how to send one |
| [Logging standard](LOGGING.md) | What every service writes down, and the rules |
| [Recovery and updates: how the Y2 updates itself](RECOVERY-AND-UPDATES.md) | Updates, going back, the recovery image |

## Building and contributing

| Page | What it holds |
| --- | --- |
| [Building Y2Linux from source](BUILDING.md) | Building images and making a release |
| [Coding standard: Y2Linux platform and Y2Reborn](CODING-STANDARD.md) | Rules for code, the gate and its ratchet |
| [Feature baseline until 1.0](FEATURE-BASELINE.md) | What 1.0 contains, what is frozen, what waits |
| [Ideas that won't be built, and why](NOT-PLANNED.md) | Ideas that won't be built |
| [Release notes format](RELEASE-NOTES-TEMPLATE.md) | How the text of a release is written |
| [Locked offline build environment](build/environment.md) | The locked, offline build environment |
| [Storage02 DIAG01 — manual BOOTIMG-only observation](build/storage-diagnostic-install.md) | Record: a diagnostic image, used by `tools/production/diagnostic.py` |

## Developers

| Page | What it holds |
| --- | --- |
| [Developing for Y2Linux](developer/README.md) | The platform's interfaces |
| [Make an app](developer/APP-GUIDE.md) | From an empty folder to the store |
| [What makes a good app](developer/APP-STANDARD.md) | The standard for apps in the store: planning, code, AI tools, after release |
| [Recipes for apps](developer/APP-RECIPES.md) | Tried code for settings, servers, errors, lists and downloads |
| [Writing a program for Y2Linux](developer/PROGRAMS.md) | Manifest, permissions, isolation, session socket, homes |
| [Sync apps: music from a server onto the player](developer/SYNC-APPS.md) | Apps that bring music |
| [English text on the Y2](developer/UI-WRITING.md) | How texts on the player are written |

## Architecture

| Page | What it holds |
| --- | --- |
| [Platform API v1](architecture/platform-api-v1.md) | Status, health, capabilities, compatibility |
| [The radio daemon (`y2-radiod`)](architecture/radio-daemon.md) | `y2-radiod`: Bluetooth and both radios |
| [Platform power contract v1](architecture/platform-power-v1.md) | Idle, sleep, shutdown, battery policy |
| [Deep suspend (full system sleep) — developer architecture](architecture/deep-suspend.md) | The path into sleep and back |
| [Storage lifecycle, space and measurements](architecture/platform-storage-v1.md) | Mounting, checks, space |
| [Partition layout](architecture/production-storage-v1.md) | Partitions and what may be written |
| [Update model](architecture/update-model.md) | What an update replaces |
| [Over-the-air updates through the Y2 recovery image (OTA-35)](architecture/platform-ota-v2.md) | Updates through the recovery image |
| [Update signatures, policy and the release index](architecture/platform-update-v1.md) | Signatures, rollback, release index |
| [Installing the Y2 recovery image (one time)](architecture/ota-recovery-install.md) | Installing the recovery image by hand |
| [USB device and owner file transfer v1](architecture/platform-usb-v1.md) | USB network and verified transfer for developers |
| [Network, clock and entropy contract v1](architecture/platform-network-time-v1.md) | Network states, clock, entropy |
| [Owner reset and state export](architecture/platform-maintenance-v1.md) | Resets and state export |
| [Reborn FFmpeg 9.0.3 production build](architecture/reborn-ffmpeg9-build.md) | The FFmpeg build Reborn uses |

## Design

| Page | What it holds |
| --- | --- |
| [Programs: Reborn separated from the platform](design/programs.md) | One program in front, homes and apps |
| [Apps for everyone: isolation, SDK, guide and store](design/app-isolation.md) | Users, permissions, seccomp, store |
| [Bluetooth: why one daemon owns the radio](design/bluetooth.md) | Why one daemon owns the radio |
| [Error reports: how they are built](design/error-reports.md) | Contents, privacy, transport, cost |
| [Internal Storage on every player: how the setup works](design/internal-storage-setup.md) | The automatic setup and its cases |
| [SD card as a USB drive](design/sd-card-usb-drive.md) | Lending the SD card to a computer |
| [Video playback: how it is built](design/video-playback.md) | Decoder driver, FFmpeg path, renderer |
| [The platform in Rust](design/platform-rust.md) | Why Rust, the crates, the rules that stay |

## Hardware knowledge

| Page | What it holds |
| --- | --- |
| [The Innioasis Y2's hardware](knowledge/hardware.md) | The board, start here |
| [Partition map and acquisition boundary](knowledge/partition-map.md) | Stock partition metadata |
| [Production stock eMMC address compatibility](knowledge/storage06-addressing-correction.md) | The three address spaces |
| [Internal storage and removable media (POWER-FINAL-08)](knowledge/internal-storage.md) | Layout, setup and rules of Internal Storage |
| [Charging current policy (POWER-FINAL-07)](knowledge/charging-current-policy.md) | Charging current for each charger |
| [The headphone DAC's crystal](knowledge/cs43131-crystal.md) | Why wired sound is 44.1 kHz only |
| [Headphone drive: loud enough for every headphone, safe by default](knowledge/headphone-drive.md) | Output level and safety |
| [Internal speaker and haptic feedback](knowledge/speaker-and-haptics.md) | Speaker amplifier and motor |
| [Faster uploads over USB: multi-packet receive DMA](knowledge/usb-receive-dma.md) | Fast copies to the player |
| [MT6582 hardware video decoder: what the stock firmware does](knowledge/video-decoder.md) | Registers of the video decoder |
| [Stock suspend reverse-engineering ledger (POWER-FINAL-16)](knowledge/stock-suspend-re-ledger.md) | What the stock firmware does in sleep |
| [STP power saving (PSM) for Y2 connectivity: protocol and design](knowledge/stp-psm.md) | The radio chip's power saving |
| [Y2 donor audit and Linux 6.18 integration decision](knowledge/donor-audit.md) | Record, September 2026: donor kernels |
| [Initial Linux RAM policy](knowledge/initial-ram-map.md) | Record, September 2026: memory policy |
| [M2 PWRAP/VUSB prerequisite — bounded read-only PMIC probe](knowledge/m2-pwrap-probe.md) | Record, September 2026: reaching the power chip |
| [M4 production charging contract](knowledge/m4-charging.md) | Record, September 2026: stock charging states |
| [M4 end-user power completion](knowledge/m4-end-user-power.md) | Record, September 2026: power completion |
| [M4 power platform](knowledge/m4-power-platform.md) | Record, September 2026: sensors and voltage conversion |
| [Storage03 correction candidate](knowledge/storage03-corrections.md) | Record, September 2026: USB and eMMC corrections |
| [Storage04: one production platform](knowledge/storage04-production-platform.md) | Record, September 2026: one production platform; goes into every first-install package |
| [Y2 storage hardware ceiling — eMMC and SD bus modes](validation/Y2-STORAGE-CEILING.md) | Bus modes of eMMC and SD card |

## Planning

| Page | What it holds |
| --- | --- |
| [Roadmap](planning/roadmap.md) | What is open |
| [Scope audits](planning/roadmap-gap-audit.md) | Scope audits and the standing rule |
| [Apps may read the listening history](planning/APP-LISTENING-PLAN.md) | The `listening` permission: decisions, format, what is to measure |
| [Media Sync](planning/MEDIA-SYNC-APP-PLAN.md) | Our app for music and videos from your own servers: plan, results and open checks |
| [Power plan 2026-11: measure, back off, batch, save](planning/POWER-PLAN-2026-11.md) | First power plan and its open checks |
| [Power plan 2026-12: field drain from the error reports](planning/POWER-PLAN-2026-12.md) | Drain in the field, findings and open work |

## Release reports

| Page | What it holds |
| --- | --- |
| [Y2Linux 1.0 Beta 10.6: the screen in apps](validation/Y2-LINUX-1.0-BETA-10.6.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.5.1: a video pauses when you leave it](validation/Y2-LINUX-1.0-BETA-10.5.1.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.5: movies and shows from your own server](validation/Y2-LINUX-1.0-BETA-10.5.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.4.10: Wi-Fi no longer interrupts Bluetooth](validation/Y2-LINUX-1.0-BETA-10.4.10.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.4.7: a new Get Apps](validation/Y2-LINUX-1.0-BETA-10.4.7.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.4.6: one rule for covers](validation/Y2-LINUX-1.0-BETA-10.4.6.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.4.5: a new Lyrics page](validation/Y2-LINUX-1.0-BETA-10.4.5.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.4.4: three fixes from your reports](validation/Y2-LINUX-1.0-BETA-10.4.4.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.4.3: lyrics from online](validation/Y2-LINUX-1.0-BETA-10.4.3.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.4.2: error reports that say more](validation/Y2-LINUX-1.0-BETA-10.4.2.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.4.1: the display starts reliably](validation/Y2-LINUX-1.0-BETA-10.4.1.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.4: mixes from your own music](validation/Y2-LINUX-1.0-BETA-10.4.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.3.2: a fix for copying folders from a computer](validation/Y2-LINUX-1.0-BETA-10.3.2.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.3.1: the same settings everywhere, a gallery for new skins](validation/Y2-LINUX-1.0-BETA-10.3.1.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.3: games can use every button](validation/Y2-LINUX-1.0-BETA-10.3.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.2.2: clearer texts on the player](validation/Y2-LINUX-1.0-BETA-10.2.2.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.2.1: fixes for reported problems](validation/Y2-LINUX-1.0-BETA-10.2.1.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.2: a newer base](validation/Y2-LINUX-1.0-BETA-10.2.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10.1: apps can bring music onto the player](validation/Y2-LINUX-1.0-BETA-10.1.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 10: apps, skins, and a new look for finding your way around](validation/Y2-LINUX-1.0-BETA-10.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 9.3.81: a start screen can be chosen again](validation/Y2-LINUX-1.0-BETA-9.3.81.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 9.3.80: apps for everyone](validation/Y2-LINUX-1.0-BETA-9.3.80.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 9.3.79: the right cover in mixed folders](validation/Y2-LINUX-1.0-BETA-9.3.79.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 9.3.78: get skins on the player](validation/Y2-LINUX-1.0-BETA-9.3.78.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 9.3.77: the brightness slider keeps up with the wheel](validation/Y2-LINUX-1.0-BETA-9.3.77.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 9.3.76: Apps, and better sleep without the radio firmware](validation/Y2-LINUX-1.0-BETA-9.3.76.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 9.3.73: SD cards that lost their music, long audiobooks, queueing songs](validation/Y2-LINUX-1.0-BETA-9.3.73.md) | Changes, tests and known issues |
| [Y2Linux 1.0 Beta 9.3.72: players that never slept, installs over other firmwares, Power Off loops](validation/Y2-LINUX-1.0-BETA-9.3.72.md) | Changes, tests and known issues |
