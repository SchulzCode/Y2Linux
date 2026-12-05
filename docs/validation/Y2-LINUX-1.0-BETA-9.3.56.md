# Y2Linux 1.0 Beta 9.3.56: cooler music playback

Release `1.0.0-beta.9.3.56`, Y2Reborn `1.0.0-beta.9.3.56`, kernel `6.18.56-y2linux-1.0.0-beta.9.3.56`, update
sequence 21400, root `2026.08-platform-v1.332`. GitHub release `baseline-309` (build 309). Previous release:
[Beta 9.3.55](Y2-LINUX-1.0-BETA-9.3.55.md).

This report is written for people who use the player. A short technical appendix is at the end.

## In one paragraph

Since Beta 9.3.36 the player plays music with the screen off on one processor core and switches the other three off.
That saves power, but the one core then often ran at its two fastest speeds, which need a higher voltage: about a
third of the time while music played, against 1–2 % before. The player got warmer than it should and the battery
went down faster ([Y2Reborn #262](https://github.com/SchulzCode/Y2Reborn/issues/262)). While cores are switched off,
the processor now stays at the speeds that share the lowest voltage. The AAC Quality setting also says now that
High uses more battery.

## What changed

- **Cooler playback with the screen off** ([Y2Reborn #262](https://github.com/SchulzCode/Y2Reborn/issues/262)):
  while the player runs on fewer cores, the processor stays at 1040 MHz or below, where it runs at its lowest
  voltage. As soon as the screen comes on, you press a button, a scan or a transfer starts, or the music needs more,
  all cores and all speeds are back.
- **AAC Quality explains its cost** (Settings → Bluetooth → Sound Quality → AAC Quality): High encodes with more effort and at up
  to 320 kbit/s. It sounds better on good headphones, but the battery drains faster and the player gets warmer.
  Standard stays the default.

## How it was tested

- **Tests**: the platform gate and the release image tests passed. A new test checks that the speed limit is set
  while cores are switched off and lifted again when they come back.
- **On a player**: the release image is installed on the developer's player (update Acknowledged, Reborn started)
  and played music to AirPods (AAC) with the screen off, three times three minutes. With the new limit the
  processor spent 1.8–3.6 % of the time at its two fastest speeds (only before the cores were switched off),
  without it 41 %. No dropouts in any of the three runs. When the screen came on, all cores and speeds came back
  at once.
- **Not measured**: how many milliamps this saves. The player has no current sensor, and the test ran on a charger.

## Updating

Settings → System → Software Update → **Update Now**. Your music, playlists, settings, Wi-Fi networks and Bluetooth
pairings stay. **Restore Previous System** (Settings → System → About, tap Version seven times, then Diagnostics) goes
back to the version you had.

## Known issues

- Everything listed for [Beta 9.3.54](Y2-LINUX-1.0-BETA-9.3.54.md#known-issues) still applies.

## Technical appendix

- Finding F83: fleet power journals (`idle_counters.frequency_ticks` between snapshots) show dark playback at
  1196/1300 MHz 1–2 % of the time up to sequence 17300 (9.3.35) and 25–35 % from 18000 on; 598 MHz fell from
  85–99 % to about 25 %. Screen-on playback rose from about 2 % to 11–17 %.
- Device A/B on 9.3.55 (dark, AirPods, 150 s each): 27.6 % top speeds as shipped; schedutil `rate_limit_us` 900
  (the old default) 87 %, so the 25-ms rate limit was not the cause; `workload.soft_playback=N` (no parking) 6.7 %;
  a 1040 MHz maximum 0 %. Cause: dark-playback core parking (Linux `6e08db6a`) leaves one core whose utilisation
  schedutil maps to the top OPPs.
- Fix: `kernel/platform/system-idle.c` holds a `FREQ_QOS_MAX` request at `parked_max_khz` (default 1040000, 0 = off,
  0644) while `parked_mask` is non-zero and lifts it on every restore; the existing one-second saturation guard
  still restores the cores (and so the speeds). Every OPP up to 1040 MHz runs at 1.15 V. Linux `b560f656`;
  AAC Quality help Reborn `4c71800`.
- Device check on build 309 (180 s each): cap on 3.6 % / 1.8 % at top OPPs, cap off 41 %; `audio_xruns` and
  `audio_recoveries` 0; decoder stalls grew equally with and without the cap; after screen wake
  `scaling_max_freq` 1300000, nothing parked.
- Images built from Linux `b352a006`, Reborn `a946bb7`.
