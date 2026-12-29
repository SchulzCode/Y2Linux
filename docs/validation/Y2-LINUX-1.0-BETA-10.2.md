# Y2Linux 1.0 Beta 10.2: a newer base

Release `1.0.0-beta.10.2`, Y2Reborn `1.0.0-beta.10.2`, kernel `6.18.71-y2linux-1.0.0-beta.10.2`, update sequence 25900,
root `2026.08-platform-v1.376`. GitHub release `baseline-354` (build 354). Previous release:
[Beta 10.1](Y2-LINUX-1.0-BETA-10.1.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **The parts underneath are up to date**: Linux, and the libraries for sound, video, Bluetooth, Wi-Fi and secure
  connections, with their makers' fixes.
- **Copying from a computer over USB is a little faster**: 16.0 MB/s instead of 14.5 in our test.
- Menus, settings and features are the same as in Beta 10.1.

## How it was tested

- The platform gate and the 591 release image tests passed.
- On the developer's player (ST7701S panel), with this very build, installed as an update:
  - every kind of file operation over USB; a 64 MiB file copied both ways came back identical;
  - MP3, FLAC up to 96 kHz, AAC and WAV: play, pause, resume, seek;
  - ten videos: nine dropped at most one frame; a 1440p video dropped 11 to 19 frames in 10 seconds;
  - one deep sleep of 42 seconds with the cable in; Wi-Fi and the SD card came back;
  - Wi-Fi, secure connections, the clock, SD card reading and writing, a Bluetooth scan, menus and two apps.
- **Not tested on a player:** a Bluetooth headset, sleep without the cable, battery use, players with the other display
  panel (GC9503V), repairing an exFAT card, and Restore Previous System from this version.

## Updating

Settings → System → Software Update → **Update Now**. Everything stays. **Restore Previous System** (Settings → System →
About, tap Version seven times, then Diagnostics) goes back to the version you had.

## Known issues

- 1440p videos, which the video chip can't play, may stutter more than before: one run on Beta 10.1 dropped 3 frames in 10
  seconds. Videos up to 1080p played well.
- One short sound gap at the start of a 1080p video was seen once and not again in eight more starts.
- Everything listed for [Beta 10.1](Y2-LINUX-1.0-BETA-10.1.md#known-issues) still applies.

## Technical appendix

- Linux 6.18.71 (was 6.18.56), Buildroot 2026.08.3, uMTP-Responder 2.0.0, OpenSSL 4.0.4, curl 8.24.0, D-Bus 1.16.6,
  Dropbear 2026.95, OpenSSH 10.6p2, FFmpeg 9.0.3, BlueZ 5.88, Mesa 26.2.8, GLib 2.90.3, SQLite 3.55.0, zlib 1.4,
  expat 2.11.0, PCRE2 10.50, libffi 3.8.3, exfatprogs 1.4.5, procps-ng 4.0.8, iperf3 3.22.2, and newer Rust crates.
- What was left out and why, and all results:
  [scope audit](../planning/roadmap-gap-audit.md#version-updates-linux-61871-buildroot-2026083-and-the-libraries--admission-2026-12-29).
- No memory, partition, `/data` schema or program interface change.
- Images built from Linux `2d79136d`, Reborn `4cca827c`.
