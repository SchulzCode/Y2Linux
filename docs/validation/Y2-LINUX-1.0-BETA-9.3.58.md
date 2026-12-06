# Y2Linux 1.0 Beta 9.3.58: Bluetooth at the screen wake, fast scrolling

Release `1.0.0-beta.9.3.58`, Y2Reborn `1.0.0-beta.9.3.58`, kernel `6.18.56-y2linux-1.0.0-beta.9.3.58`, update
sequence 21600, root `2026.08-platform-v1.334`. GitHub release `baseline-311` (build 311). Previous release:
[Beta 9.3.56](Y2-LINUX-1.0-BETA-9.3.56.md) (9.3.57 was a test build only and was not published).

This report is written for people who use the player. A short technical appendix is at the end.

## In one paragraph

Since Beta 9.3.54 the player switched Wi-Fi off after five minutes of music with the screen off and back on when
the screen came on. Wi-Fi and Bluetooth share one radio chip: switching Wi-Fi on held up the music to Bluetooth
headphones for about half a second, and some headphones dropped out each time the screen came on
([Y2Reborn #265](https://github.com/SchulzCode/Y2Reborn/issues/265)). While music plays to Bluetooth headphones,
Wi-Fi now stays on, as it did before 9.3.54. This release also makes fast scrolling with the wheel easier to
control ([Y2Linux #64](https://github.com/SchulzCode/Y2Linux/issues/64),
[Y2Reborn #256](https://github.com/SchulzCode/Y2Reborn/issues/256)).

## What changed

- **No Bluetooth dropout when the screen comes on**: with Bluetooth headphones playing, Wi-Fi is no longer switched
  off while the screen is dark. With wired headphones or the speaker it still switches off after five minutes, as
  in 9.3.54 to 9.3.56, which saves battery. Internet radio keeps Wi-Fi on as before.
- **Fast scrolling you can control**: the wheel sends its clicks on a 10-ms grid and a fast spin has a short hitch
  every few clicks. The player now takes the spin's speed from the middle three of the last five clicks, which
  ignores the hitch and the quickest click. Letters Start (Settings → Buttons & Wheel → Fast Scrolling) keeps its
  13 levels, now spaced so that each one behaves differently. In letter mode a fast spin moves one letter per
  150 ms instead of racing through the alphabet, and two rows per click only come on a quick turn (under 66 ms a
  click). Your saved level stays.

## How it was tested

- **Tests**: the Reborn tests, clippy, the platform gate and the release image tests passed.
- **On a player**: the release image is installed on the developer's player (update Acknowledged, Reborn started).
  180 wheel spins of six kinds (careful, quick rows, fast, flat-out, overshoot and back, spin then step) were sent
  to the player at five Letters Start levels; where the list stopped matched the computed result in all 180.

  | Letters Start | careful | quick rows | fast | flat-out |
  | --- | --- | --- | --- | --- |
  | Easiest | never | 6 of 6, 5th click | 6 of 6, 5th | 6 of 6, 5th |
  | -3 | never | 2 of 6, 11th | 6 of 6, 5th | 6 of 6, 5th |
  | Normal | never | never | 5 of 6, 7th | 6 of 6, 7th |
  | +3 | never | never | 5 of 6, 16th | 6 of 6, 8th |
  | Hardest | never | never | 1 of 6, 13th | 5 of 6, 15th |

- **Bluetooth**: the cause was found in error reports (see the appendix); the fix was not yet checked on a player
  with headphones playing for more than five minutes with the screen off.

## Updating

Settings → System → Software Update → **Update Now**. Your music, playlists, settings, Wi-Fi networks and Bluetooth
pairings stay. **Restore Previous System** (Settings → System → About, tap Version seven times, then Diagnostics) goes
back to the version you had.

## Known issues

- If music was paused long enough for Wi-Fi to switch off and you then start it from the headphones with the
  screen off, turning the screen on can still cause one short Bluetooth dropout.
- Everything listed for [Beta 9.3.54](Y2-LINUX-1.0-BETA-9.3.54.md#known-issues) still applies.

## Technical appendix

- Finding F84 (report f438f6e5, install 9fddc85b, 9.3.56): all five BlueALSA `Y2 stall: stream N ms behind real
  time` warnings (440–685 ms) sit next to the kernel's `<wifi> send Wi-Fi Start command`; wakes of a parked system
  without a Wi-Fi start (11:37:49, 11:55:14) did not stall, and a Wi-Fi start without a wake gave an ALSA xrun.
  Fleet reports since 2026-11-20 (deduplicated): stalls next to a Wi-Fi start 1–2 per release up to 9.3.53,
  28 on 9.3.55, 36 on 9.3.56; stalls after a screen wake without a Wi-Fi start 0 on 9.3.55/9.3.56, so core
  parking is not the cause.
- Cause: Reborn `32342af` (power plan 2026-12, 3b, Beta 9.3.54) let `wifi_idle_power_down` run during dark local
  playback; the screen wake's `wifi_idle_restore` then powers the radio up under a running A2DP stream.
  Fix Reborn `5d2089e`: `wifi_idle_tick` passes `streaming || headphones` (playing to `AudioOutput::Bluetooth`) as
  `in_use`. While headphones stream, their link keeps the BTIF clock and deep idle busy anyway.
- Wheel: Reborn `4901779` (9.3.57: median of five, 13 levels, `LETTER_PACE` 150 ms, `WHEEL_DOUBLE_STEP_US` 66 ms) and
  `5d278f2` (spin speed = mean of the middle three of the last five gaps; ladder (80,4) (64,4) (60,4) (56,4) (54,4)
  (54,5) (54,6) (50,6) (50,7) (46,7) (46,10) (44,10) (36,10) ms/detents, Normal (54,6)). Evidence:
  Y2Reborn `docs/ui/REBORN-WHEEL-CADENCE.md`. Device replay on build 311: `/dev/input/event3` over SSH, 36 synthetic
  spins × 5 levels, Letters Stay 0.7 s, 180/180 end focus equal to the model.
- Images built from Linux `e9a1fc8f`, Reborn `376aa2d`.
