# Y2Linux 1.0 Beta 9.3.54: fast scrolling you can tune, lists without stray rows, radios that rest

Release `1.0.0-beta.9.3.54`, Y2Reborn `1.0.0-beta.9.3.54`, kernel `6.18.56-y2linux-1.0.0-beta.9.3.54`, update
sequence 21200, root `2026.08-platform-v1.330`. GitHub release `baseline-307` (build 307). Previous release:
[Beta 9.3.53](Y2-LINUX-1.0-BETA-9.3.53.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In one paragraph

Fast scrolling, the way a quick spin through a long list jumps from letter to letter, now has settings of its own:
how fast you have to spin before the letters come, how long they stay after you stop, and whether Albums and
Cover Flow jump by letter at all. People spin the wheel very differently, so the player no longer guesses one
speed for everyone. Lists also no longer show a stray row over the title or the status bar with Smooth Scrolling
off, and the player rests Wi-Fi and an unused Bluetooth radio while the screen is off, to save battery.

## What changed

- **Fast Scrolling settings** (Settings → Buttons & Wheel → Fast Scrolling;
  [Y2Reborn #256](https://github.com/SchulzCode/Y2Reborn/issues/256),
  [#171](https://github.com/SchulzCode/Y2Reborn/issues/171)):
  - **Letters Start**, a slider from Easiest to Hardest: how quick and how long a spin has to be before Songs,
    Artists, Albums and Folders jump by letter. Easier brings the letters with a gentle spin; Harder needs a quick,
    long one, so a fast turn still moves row by row. Normal is exactly how it was before.
  - **Letters Stay**, a slider from 0.5 to 2.0 seconds (0.7 s as before): how long the letter stays after the last
    step. While it shows, each step goes to the next or the previous letter, so a longer time gives you more room
    to turn back when you went past the letter you wanted.
  - **Letters in Album Views**, a switch (on as before): off, Albums and Cover Flow never jump by letter, and a fast
    spin moves at most two albums at a time, so you can browse by the covers.
  - Select on a slider, turn the wheel (the change works at once), Select again to keep it. Holding Select on a
    setting explains it and puts it back to how it came.
- **No stray rows with Smooth Scrolling off**
  ([Y2Reborn #248](https://github.com/SchulzCode/Y2Reborn/issues/248)): a list draws one extra row above and below
  so it can slide in. With Smooth Scrolling off those rows were never hidden and showed over the title and the
  status bar, in Reborn's look and in skins. They stay hidden now.
- **Radios that rest while the screen is off**: during music from the player's own storage with the screen off,
  Wi-Fi turns off after a few minutes (an internet radio station keeps it, and a station started in the dark brings
  it back). Last.fm scrobbles wait and are sent later; Now Playing isn't sent meanwhile. A Bluetooth radio that is on
  but not used (nothing connected, music on the headphone jack or the speaker) turns off after 10 minutes with the
  screen off on battery, and comes back when the screen turns on; your Bluetooth switch stays as you set it.
  Headphones switched on while it rests connect after you turn the screen on.
- **Better battery reports**: an error report now says why a dark player was awake, and a player that drains 10 mA
  or more over three hours of sleep sends one report about it (once per start), so such nights can be found.

## How it was tested

- **Tests**: the platform gate and the release image tests passed. New tests: a list with Smooth Scrolling off looks
  exactly like one without any animation (it fails on the old code); the wheel's letter speed for each Letters
  Start level, including that the hardest level also holds back the fastest row speed; the Fast Scrolling page,
  its sliders and limits; Letters Stay's time; Albums without letters.
- **On a player**: the release image is installed on the developer's player (update Acknowledged, Reborn started).
  With Smooth Scrolling off, a long list scrolled down and up shows no stray rows. Fast Scrolling was tried with
  wheel spins of a set speed: at 55 ms per step Normal brings the letters and Hardest keeps rows; at 95 ms per step
  Easiest brings the letters where Normal keeps rows. The sliders, their limits and the help lines were checked on
  the screen. Letters in Album Views and the resting radios were tested on the computer only; a night asleep on
  this release is still owed.

## Updating

Settings → System → Software Update → **Update Now**. Your music, playlists, settings, Wi-Fi networks and Bluetooth
pairings stay; Fast Scrolling starts as it was before. **Restore Previous System** (Settings → System → About, tap
Version seven times, then Diagnostics) goes back to the version you had.

## Known issues

- Bluetooth headphones switched on while the screen has been off for more than 10 minutes on battery (with nothing
  connected) connect only once you turn the screen on.
- Everything listed for [Beta 9.3.52](Y2-LINUX-1.0-BETA-9.3.52.md#known-issues) still applies.

## Technical appendix

- #248: `motion::apply` skipped `Moving::List/Rows/Scroll` entirely when `smooth_scrolling` was off, but lists still
  draw one row above and below while `ui_motion` is on. The list now lands at once (`motion.reset(key, target)`)
  and the rows outside are still hidden; only `Moving::Focus` is skipped. Reborn `145d689`.
- Fast Scrolling: `reborn_core::FastScroll` (`letters_start` 0–6, `letters_stay_ms` 500–2000, `album_views`),
  `Effect::SetFastScroll`. Letters Start maps to the wheel driver's gate (smoothed interval, detents of one
  rotation): (110 ms, 4), (95, 5), (80, 5), **(70, 6)**, (60, 7), (52, 8), (45, 10); `InputManager::set_letter_gate`
  is set per event next to the hold time, and the 4-step needs the gate too. Album views off: `Screen::Albums` is not
  lettered and the suggestion is capped at 2. Reborn `fb4b75b`.
- Power plan 2026-12 ([plan](../planning/POWER-PLAN-2026-12.md)): Linux `1cfb9335` (energy.json awake reasons and
  sleep runs, `sleep_failure` "sleep drain" trigger, entry-state rows), Reborn `32342af` (awake.json, Wi-Fi off in
  dark local playback, Bluetooth `IdlePower(false)` after 10 dark minutes on battery, crossfade's heavy class only
  around a track change).
- Images built from Linux `b8f9bc99`, Reborn `fb4b75b`.
