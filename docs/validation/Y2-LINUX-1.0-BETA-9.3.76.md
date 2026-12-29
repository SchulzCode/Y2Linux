# Y2Linux 1.0 Beta 9.3.76: Apps, and better sleep without the radio firmware

Release `1.0.0-beta.9.3.76`, Y2Reborn `1.0.0-beta.9.3.76`, kernel `6.18.56-y2linux-1.0.0-beta.9.3.76`, update
sequence 23700, root `2026.08-platform-v1.355`. GitHub release `baseline-332` (build 332). Previous release:
[Beta 9.3.73](Y2-LINUX-1.0-BETA-9.3.73.md); 9.3.74 and 9.3.75 were test builds.

This report is written for people who use the player. A short technical appendix is at the end.

## In short

- **Apps.** You can put other programs beside Reborn, or start one in place of it: copy an app's folder into **Apps**,
  then open **Home > Apps**. See the [Apps guide](../APPS.md) and, to make one,
  [Writing a program for Y2Linux](../developer/PROGRAMS.md). (Y2Linux #189, #183)
- **A player without the radio firmware sleeps properly.** It went to sleep, but only lightly, and used much more battery
  than it should. (follow-up to Y2Linux #197 and Y2Reborn #326)
- **Play works after the queue has ended.** It starts the queue again, or goes on to a song you added since.
  (Y2Reborn #319)
- **A single wheel step glides** instead of jumping most of the way at once. (Y2Reborn #301, by jonasevcik)
- **Cover Flow's tilted covers have smooth edges.** (Y2Reborn #264, #266, by jonasevcik)
- For people who bring Reborn to other players: Reborn finds the headphone jack, FM radio, DAC and vibration motor by names
  the platform gives it. (Y2Reborn #260)

## How it was tested

- The platform gate, the Reborn tests and the release image tests passed.
- On the developer's player: sleep with and without the radio firmware, Play after the end of a two-song queue, the radio
  chip's start, an exFAT SD card before and after sleep, and installing, opening and leaving an app.
- Sleep was judged by the state the chip reports. How much battery the fixed sleep saves was not measured.
- The fixes of Beta 9.3.73 for damaged and slow SD cards have still not been tried with such cards on a real player.

## Updating

Settings → System → Software Update → **Update Now**. Your music, playlists, settings, Wi-Fi networks and Bluetooth
pairings stay. **Restore Previous System** (Settings → System → About, tap Version seven times, then Diagnostics) goes
back to the version you had.

## Known issues

- Everything listed for [Beta 9.3.73](Y2-LINUX-1.0-BETA-9.3.73.md#known-issues) still applies, except the higher battery use
  asleep without the radio firmware.
- Music stops while an app is open. An app can use everything on the player: install only what you trust.

## Technical appendix

- F87 follow-up: LK leaves MD1 powered. Switched off without its firmware ever having run, it keeps its 26 MHz request
  raised (`r13` bit 4) and the PCM ended in event `0x90010000` instead of `0x90100000`. Vendor
  `internal_md_power_down` masks plus a 1 s wait did not clear it (test builds 329 and 330). `y2_spm_standby()` now leaves MD1
  out of `SPM_AP_STANBY_CON` (bit 19) while MD1 is off in both power status copies and still asks. On the player:
  `event=0x90100000 r13=0xe8060010 md_settle=128`; with firmware unchanged, `r13=0xe8060000 md_settle=99`.
- #319: Reborn keeps which entry the queue ran out on; Play goes on behind it or starts at the first entry.
- #301: a glide's first frame after a pause counts as one frame of motion, not as the whole pause.
- #266: the one-texel gutter of a cover keeps the edge colour at zero alpha and the quad reaches into it; no multisampling.
- Programs: [Programs plan](../design/programs.md).
- Images built from Linux `0877f7e4`, Reborn `a37f3209`.
