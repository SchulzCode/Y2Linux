# Roadmap

What is open, as of 1.0 Beta 10.4.7 (1 January 2027). What the player does today is in the
[current state](../CURRENT_PLATFORM_STATE.md); what 1.0 contains is fixed in the [feature baseline](../FEATURE-BASELINE.md).
A line here is not permission to build, flash or publish anything.

## Before 1.0

| Topic | What is missing | Where |
| --- | --- | --- |
| Sleep drain | Why about one start in five sleeps at 25 to 36 mA. Reports carry the needed state since December; a report from a bad start is awaited | [Power plan](POWER-PLAN-2026-12.md), [#198](https://github.com/SchulzCode/Y2Linux/issues/198) |
| Awake drain | A current meter, to split the 55 to 70 mA floor with a dark screen | [Power plan](POWER-PLAN-2026-12.md), [phase 1](POWER-PLAN-2026-11.md) |
| Shutdowns during playback | Cause unknown | Error reports |
| Apps | Update and Update All with a real update; several pages of apps; sleep with an app in front | [Audit](roadmap-gap-audit.md) |
| For You | A source for music that is not on the player (Last.fm wants a Pro account since December 2026); weeks of real listening to judge the mixes; a large library with poor tags | [Audit](roadmap-gap-audit.md) |
| Apps that read what was played | The copy's time and size on a player with a large history; then a release with interface 5 | [Plan](APP-LISTENING-PLAN.md) |
| Sync apps | SD card pulled during a sync, full SD card, battery use | [Audit](roadmap-gap-audit.md) |
| SD card as a USB drive | Windows, macOS, FAT32, cable pulled without ejecting | [Design](../design/sd-card-usb-drive.md) |
| USB copies | Cable pulled during a copy, Windows Explorer, USB after many wakes | [Receive DMA](../knowledge/usb-receive-dma.md) |
| Going back to stock | A complete restore, confirmed by an owner | [Installation](../INSTALL.md#going-back-to-stock) |
| Building elsewhere | A build on a second computer | [Building](../BUILDING.md) |
| Radio | HLS-only stations | [#137](https://github.com/SchulzCode/Y2Linux/issues/137) |
| Storage check | "Storage Check Failed" reports | [#174](https://github.com/SchulzCode/Y2Linux/issues/174) |

## After 1.0

The list, with the issues behind it, is in the [feature baseline](../FEATURE-BASELINE.md#after-10). Ideas that won't be built
are in [NOT-PLANNED.md](../NOT-PLANNED.md).

## Keeping this page

A finished line is deleted, not ticked off; the [changelog](../CHANGELOG.md) tells what was released. Earlier roadmaps:
[archive](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/planning/platform-v1-roadmap.md).
