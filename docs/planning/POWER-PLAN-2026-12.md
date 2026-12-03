# Power plan 2026-12: field drain from the error reports

Owner question 2026-12-03 (users say battery life is worse than stock) and request ("do all the points now").
Entry audit: [roadmap-gap-audit.md](roadmap-gap-audit.md#power-plan-2026-12-entry-audit--2026-12-03).
Follows [POWER-PLAN-2026-11.md](POWER-PLAN-2026-11.md).

## Evidence that started it

Every uploaded error report from 9.3.40 (sequence 18300, the first with a working `energy.json`) to 9.3.53:
59 reports, 31 players, 77 energy records, 1502 five-minute power-journal intervals (≈370 h awake, ≈650 h asleep).
Awake drain is the stock OAM model ((OCV(SOC) − V) / R) integrated by the power daemon; no current sensor, so
absolute values may be 20–30 % off while comparisons between states hold. Cross-check: report d539e0ce (#169, a
boot that never slept) reads ≈71 mA and its reporter saw 50 % overnight.

Interval labels come from the snapshot's runtime PM (display `14007000.ovl`, audio `11220000.audio-controller`,
connectivity `18070000.connectivity`), cores online and cpuidle times. Medians:

| State | Drain |
| --- | --- |
| Asleep, good boot | 1–6 mA |
| Asleep, bad boot (≈ 20 % of boots) | 25–36 mA |
| Awake, dark, nothing on | 55–70 mA |
| Dark, Bluetooth powered | 62 mA (one core), 78 mA (four) |
| Dark, wired playback | ≈ 103 mA radios off, ≈ 118 mA radios on |
| Screen lit | ≈ 150–160 mA |

Findings:

1. **Bad-sleep boots.** Sleep is bimodal; the same players flip from boot to boot (8249dac0: 1.7 / 1.8 / 15 /
   36 mA; 144fd315: 1.9 / 26.9; 19ab4c3a: 0.7 / 29). Real voltage falls (98b17ad4: 3906 → 3762 mV in 12 h with
   13 s awake), not post-charge relaxation. Every logged sleep field (SPM power, INFRA, PMIC sleep, lp_sel,
   panel, VGP2, wheel) is the same on good and bad boots of one player; settings and output do not separate them.
2. **Awake dark floor 55–70 mA.** DORMANT covered 3 % of 370 awake hours (SLIDLE 12.5 %), refused by online
   cores, the CONN power domain (`domain_blockers` bit 1) and the APDMA/BTIF clocks (`peri_blockers` 0x100800)
   whenever Bluetooth is on, and by any playback lease. Intervals with DORMANT > 50 % still read ≈ 55 mA, so most
   of the floor is outside the CPU (memory, rails, clocks); only a meter can split it.
3. **Wired playback +40 mA** over the floor; a powered radio adds ≈ 15 mA; four cores instead of one ≈ 10–15 mA.
   `deep_idle_audio` (32) shows no measurable gain (101 vs 104 mA).
4. **Bluetooth powered alone costs no more than nothing** (62 vs 55–70 mA): STP PSM (plan 2026-11, phase 7)
   stays off; it is not the lever it looked like.

## Phases and state

| # | Phase | State |
| --- | --- | --- |
| 1a | Why the dark player is awake | DONE in source: Reborn writes `/run/y2/awake.json` (`y2p_contract::sleep::Awake`: screen_on, playing, busy, headset_pause, charger_hold, recent_activity, retry_wait, requested; and the output) on a change; `energy.json` adds `awake_seconds` / `awake_gauge_mah` per reason, `output_seconds` (dark playback per output), `cores_seconds`, and `radio_seconds` `bluetooth_connected` / `bluetooth_streaming`; each power-journal snapshot adds the connectivity line, radiod's radios in use, the awake record and `dormant_playback`; `summary.py` prints them |
| 1b | Bad sleeps report themselves | DONE in source: `energy.json` `sleep_runs` (sleeps with ≤ 180 s awake between them, their hours, gauge mAh and mA, last 8); a run of ≥ 3 h at ≥ 10 mA fires `sleep_failure` "sleep drain … mA over … h" once per boot (the receiver's trigger set is unchanged, no Worker deploy) |
| 1c | Board state at sleep entry | DONE in source: the `kernel_suspend` diagnostic row adds `entry_state`: `/sys/kernel/debug/gpio` (requested lines: amplifier, DAC, radio chip, backlight enables), the regulator summary, the connectivity line, backlight brightness, and sha256 fingerprints of `pinmux-pins` / `pinconf-pins` |
| 2 | Fix the bad-sleep boots | WAITING for 1b/1c reports from a bad boot; then the differing component is powered down in the suspend path behind a switch. Suspects by size: the radio chip not in low power, the AW87559 left enabled, the backlight boost, the SD card |
| 3a | Crossfade's heavy class only around a change | DONE in source (Reborn): `Settings::playback_heavy_at`: the last `crossfade_ms` + 15 s of a song and its first 5 s; never for a stream or an audiobook part. Underruns keep their 5-min hold |
| 3b | Wi-Fi off during dark local playback | DONE in source (Reborn): `wifi_idle_power_down` now refuses only for a stream (internet radio) or a task; a station started while dark brings Wi-Fi back; scrobbles wait in their durable queue, Now Playing is not sent while off |
| 3c | An unused Bluetooth radio off while dark | DONE in source (Reborn): after 10 dark minutes on battery, with the output not Bluetooth, nothing connected, awaited, pairing or scanning, `IdlePower(false)` (radiod `BluetoothPower { persist: false }`); the screen wake powers it up. Headphones switched on meanwhile connect after the next wake |
| 3d | DAC after a pause | DROPPED on evidence: dark, the 180-s wired hold already ends at automatic sleep (60 s); lit, it is an attended pause, and a shorter hold restarts the crystal more often (#52/#54) |
| 4a | DORMANT during dark playback | DONE in source, OFF: `workload.dormant_playback` (0644, default N): PlaybackNormal no longer blocks DORMANT; for an A/B night with `echo Y > /sys/module/workload/parameters/dormant_playback` |
| 4b | STP PSM | Unchanged, off by default (finding 4) |
| 4c | The dark floor | WAITING: a battery-line meter (plan 2026-11 phase 1, `power-profile.json`) |

Each phase: `GATE OK` before commit, a test build on the owner's player before anything is published.

## Device checks owed

- 1a: `energy.json` after a dark wired session shows `awake_seconds.playing`, `output_seconds.wired`,
  `cores_seconds`; `/run/y2/awake.json` follows pause (`recent_activity` → `requested`) and a Bluetooth pause
  (`headset_pause`).
- 1b: a night shows one open run with its mA; `summary.py` prints `sleep runs:`.
- 1c: a `kernel_suspend` row carries `entry_state` with a non-empty `gpio` and `regulators` (debugfs mounted).
- 3a: crossfade on, screen dark: the lease is `PlaybackNormal` mid-song and `PlaybackHeavy` near the end; no xruns
  or audible change at the crossfade.
- 3b: dark wired playback: Wi-Fi off after 5 min (`wifi idle_power_down` with `playing:true`), back at the
  screen wake; internet radio keeps it; a queued station started dark brings it back; scrobbles sent after.
- 3c: dark wired playback with Bluetooth on and no headphones: `bluetooth idle_power_down` after 10 min,
  Bluetooth on again at the screen wake; the saved switch unchanged after a restart; AirPods reconnect after wake.
- 4a: A/B night or session with the switch: `dormant_entries` during playback, Reborn `audio_xruns` 0.
