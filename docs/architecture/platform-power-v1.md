# Platform power contract v1

## Idle and sleep

Two mechanisms, both on in every release:

- **Deep idle (C3) while awake.** `S05y2-cpu-idle` turns it on for CPU0 once per boot, after checking identity, taint and
  the SPM, interrupt, timer and context foundations; it reads the controls back and rolls back on a failure. CPU1 to 3
  don't use it. Clock, power-domain, UART and deadline guards decide each entry.
- **Full system sleep.** `y2-platform sleep request`, or the platform's own rule when the screen is dark and nothing
  plays, suspends the player ([deep suspend](deep-suspend.md)). Power, the cable, the clock and battery events wake it.
  Darkening the screen alone never suspends.

`y2-platform cpu-idle-policy stop` turns C3 off for the current boot and prevents another start from overriding that
choice. The boot options `y2.deep_idle=off` and `y2.cpu_safe=1` keep the safe fallback.

`y2-platform status cpu` publishes `idle_completion.C3.boot_policy`, sourced from
`/run/y2/cpu-idle-policy.json` (schema `org.y2linux.cpu-idle-policy/v1`). It carries
boot ID, state, reasons and control readbacks; failed activation includes rollback
errors. States are Enabled / Skipped / Failed / Disabled. Missing/stale evidence
is not successful activation. A start runs once per boot, respects explicit owner
controls and never overrides a later stop; this service adds no polling loop.
The first start of a boot also sets schedutil's `rate_limit_us` to 25000 (25 ms; Y2Reborn #176), also when deep
idle is skipped, and records the readback as `rate_limit_us`. Ordinary playback (`PlaybackNormal`) no longer keeps
cores online while the screen is dark (`/sys/module/workload/parameters/soft_playback`, since Beta 9.3.36).

## Shutdown and battery ownership

Normal `/sbin/poweroff`, `/sbin/reboot`, Reborn user requests and future update
reboots enter `y2-platform shutdown poweroff|reboot --reason user|service|update`.
A private Unix socket uses SO_PEERCRED. Only root may request a transition; only
the recorded Reborn PID/start-time can acknowledge the current request UUID.
There is one monotonic deadline, never extended by duplicate requests.

`/run/y2/shutdown.json` publishes schema, current boot ID, request ID, intent,
reason, requested time, deadline, client identity and acknowledgement. Reborn
checks every 250 ms, stops audio, checkpoints session, stops scanning, checkpoints
WAL and closes the single database connection. Ready means those steps completed;
a failed step reports Failed. A missing/failed acknowledgement cannot block the
platform beyond the ten-second grace. The platform stops services (two bounded
three-second calls), records the journal (one second per attempt), syncs (five
seconds), then requests BusyBox init's standard shutdown (two seconds). No forced
reboot syscall or charger/PMIC programming is introduced. Kernel uninterruptible
I/O or final hardware poweroff cannot be guaranteed by a userspace deadline.

The dedicated supervised policy process runs independently of Reborn. Five short
exits exhaust its restart budget. Its once-per-second heartbeat becomes
Unavailable after five seconds; the status API never retains a stale Normal.
Restart during the same boot resumes a pending intent at its original deadline;
no intent is replayed across boots. Journal orderly_shutdown means orderly
software preparation reached its final record, not observed hardware power loss.

Battery observation uses BAT0 voltage_now/present. USB presence is not assumed to
supply positive net battery current. The **current shipped schema-2 policy is
enabled but provisional**: critical/low/recover values are 3.4/3.5/3.6 V, five
critical samples and ten-second grace. Its source text explicitly identifies a
conservative stock-boundary floor, not a measured discharge curve. Provisional
voltage-derived SOC is not calibrated pack current/capacity. A private
`/data/system/platform/power-policy.json` can override the shipped policy; the
loader accepts schema 1 or 2 with ordered voltage thresholds, critical_samples
(1–60), grace_seconds (3–30) and an evidence reference/source. Schema 2 also
validates ordered warning/critical/shutdown SOC values; SOC-triggered shutdown
requires hardware or calibrated-estimate confidence. An evidence string is not
software certification. Missing/invalid sensors report Unavailable. Debounce/
hysteresis implement Normal/Low/Critical/ShutdownPending; no charger limit
changes. [Power evidence](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/knowledge/hardware-final-power-evidence.md) explains
missing pack current, pack temperature and measured reserve qualification.
