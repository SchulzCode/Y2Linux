# Error reports: how they are built

Opt-in reports from players to the maintainer, in every release since Beta 8.10. For owners:
[Error reports](../ERROR-REPORTS.md). The receiver and the tools to read reports: [tools/reports](../../tools/reports/README.md).
Code: `platform/crates/y2-platform/src/commands/reports/`.

## Decisions (owner, 2026-10-18)

| Topic | Decision |
| --- | --- |
| Receiver | **Cloudflare Worker + R2** at `reports.schulzcode.dev` (the domain is already on Cloudflare). The home server was checked and is well maintained, but it is home/Tailscale-only today, and opening Nginx Proxy Manager to the internet would expose every proxy host (none has an access list) and put the home IP into the firmware. |
| Content | **Scrubbed raw logs**: everything the player records (kernel, platform, recovery/update, Reborn), hardware IDs and live state, with personal data replaced (below). |
| Sending | **Automatic + manual**: an error queues a report that uploads in the background over Wi-Fi; Settings has *Send Report Now*. Only after the user opted in. |
| Linking | **Random install ID**, made on the player (never derived from a serial), shown in Settings and resettable. |
| Asking | One question after the update, then the switch in Settings (see *Further decisions*). |

## What a report contains

One gzip-compressed tar per report, `report.json` (index, identity, trigger, section sizes and scrub counts) plus one
file per section. Budget 2 MiB compressed (8 MiB until the cost review of 2026-10-19; real reports ≈0.5 MB); a section that does not fit is cut from the oldest end
and the cut is recorded.

### Identity and trigger

- Report schema, report ID (random), install ID, trigger class and detail (see *When*), wall time (UTC) and uptime,
  boot ID, boot count, UTC offset (not the zone name).
- Release, update sequence, Y2Linux and Reborn commits, kernel and root filesystem versions, build ID; update state
  (`/data/updates/state.json`: state, sequence, previous sequence, timings, failure).

### Hardware

- SoC and CPU revision, RAM, panel (`panel_kind`, LK's `lcm=` token and `panel=`), stock bootloader identity (SHA-256
  of LK and preloader regions: tells 3.2.0 from 3.2.1 units, #45/#46).
- eMMC: name, manfid, oemid, PRV, firmware, date, size, EXT_CSD feature bytes and life/EOL. **Not** the CID serial.
- SD card: manfid, oemid, name, date, size, bus mode. **Not** the CID serial.
- MT6323 CID, CS43131 revision, APT32F firmware, CONSYS chip/HVR/FVR, input devices, partition table.
- Battery and charger: voltage, current, the charger's raw readings (`baton_raw`, `isense_raw`, source), capacity,
  temperatures, thermal zones.

### Kernel

- The whole kernel ring buffer (`dmesg`, 1 MiB buffer), the persistent crash record of the previous boot
  (`/sys/fs/pstore/*`), `/data/logs/system.log` and `system.log.0`.
- Taint, warning count, `/proc` state: version, cmdline, meminfo, vmstat, loadavg, interrupts, softirqs, cpuinfo,
  pressure; suspend statistics and wakeup sources; cpuidle and cpufreq statistics (time in state); regulator and
  clock summaries (debugfs); mounts and space; ext4 error counts; process list with RSS and CPU time.
- Y2 driver status nodes already used by the platform: SPM, CIRQ, USB (`status`, `rxdiag`), MMC, connectivity
  (`/sys/devices/platform/18070000.connectivity/status`), panel parameters, codec registers (`regmap` of 1-0030),
  `y2_boot`.

### Platform (Y2Linux services)

- Health (`y2-platform health`), the existing allowlisted tester export (`diagnostics.py`), boot record
  (`boot.json`, `previous-boot-evidence.json`, `/run/y2/boot-stages.jsonl`, `boot-trace.jsonl`), the retained
  per-boot archives (`/data/system/platform/retained/*.tar`).
- Power: `power-journal.jsonl` and `sleep-diagnostics.jsonl` (last 1 MiB of each), `suspend-last.json`,
  `product-sleep-guard.json`, `power-features.json`, `rtc-policy.json`, `time-last.json`, `battery-ui.json`.
- Update and recovery: `/data/updates/*.json` (state, recovery-last, boot-check-last, download, last-check,
  restart), `/data/logs/recovery-last.log`, `recovery-display.txt`, `/run/y2/update-*.json`.
- Every runtime state file in `/run/y2` (`*.json`, `*.jsonl`, `*.log`: connectivity, wifi, dhcp, network,
  coexistence, codec runtime, media and storage, MTP events, USB transfer, time, readiness, ssh), scrubbed.

### Reborn

- All Reborn logs (`/data/reborn/logs/*.jsonl`: current, previous-1, previous-2, splash and startup, ≈2.1 MiB;
  every subsystem: playback, alsa, audio, power, wifi, bluetooth, scanner, graphics, startup, …).
- The last crash (`panic-last.json`) and the latest diagnostic bundles (`/data/reborn/diagnostics/*.tar.gz`).
- Live state from the control socket: `rebornctl status`, `health`, `metrics`, `audio`, `snapshot`, `events`.
- Settings from `session.json`, **projected**: every setting value, the queue length and position, the output kind,
  the current track's technical data (codec, rate, bits, channels, duration, ReplayGain present), never titles,
  artists, paths, playlists or account data. Last.fm: only signed-in yes/no and queue counts.
- Library statistics from `library.db`: counts per codec, sample rate, bit depth and source, scan errors by class,
  database size and schema version. No names.

## What is never sent, and how

Two layers, both in one module (`platform/crates/y2-platform/src/commands/reports/`, `scrub()`), applied to every byte of every
section before it is written:

1. **Known secrets of this player**, collected at report time and replaced wherever they appear: saved Wi-Fi
   network names and passphrases, the current BSSID, Bluetooth device names and addresses (paired and seen), the
   Last.fm user name and session key, the SSH key comment, the hostname, the player's own MAC and IP addresses.
   Exact-match is robust where a pattern is not (an SSID can be any text).
2. **Patterns**: MAC addresses (keep the first three bytes, the maker; mask the rest), IPv4/IPv6 (keep the class:
   loopback, link-local, USB `10.42.0.x`, private, public), serial-like fields (CID, `serial`, `machine-id`), e-mail
   addresses, URLs (keep the host, drop path and query), paths below `/media` (keep the extension:
   `<media>/…/*.flac`).

Replacements are stable within one report (a keyed hash: `<ssid#3fa2c1>`, `3C:22:FB:<mac#9b01e2>`, with a random
key per report that is never written), so a log still shows that the same network or device came back. `report.json` counts the replacements per class.

Not collected at all: `library.db` contents, `scrobbles.jsonl`, `lastfm.json`, Wi-Fi configuration, Bluetooth bond
keys, SSH keys, `/data/system/dbus/machine-id`, entropy seed, artwork caches, any file below `/media`.

Tests: canary values (an SSID, a passphrase, a Bluetooth name, a Last.fm user, a MAC, an IP, a CID, a music path)
are planted in every source of a synthetic player tree, a report is built, and none may appear in it. The same runs
against a copy of real logs from the owner's player kept outside Git.

## When a report is made

Only with *Error Reports* on. At most one report per trigger class per boot, at most five a day; the queue holds three
(oldest dropped).

| Trigger | Detected by |
| --- | --- |
| Kernel crash on the previous boot | pstore record at boot |
| Kernel warning / taint | taint flags or warning count rising |
| Unclean restart, watchdog reset | `previous-boot-evidence.json` (no orderly shutdown, reset cause) |
| Reborn crash or restart by its supervisor | a new `panic-last.json`, supervisor restart count |
| A required Reborn worker or subsystem failed | Reborn `health` |
| Update failed or rolled back, recovery entered | `/data/updates/state.json`, `recovery-last.json` |
| Sleep failure (a failed resume, tasks that would not freeze, a driver error other than -EBUSY; not a sleep a wake event cancelled) | `/sys/power/suspend_stats` |
| Radio failure (the connectivity chip reports an error) | connectivity status `error=` (not `wifi-failure.json`: it is rewritten on every connection and names the network's answers) |
| Dark display (DSI register lag, no frame) | kernel log lines of the display driver |
| Program failure (the home or an app ended badly, a service gave up) | `program-exits.jsonl`, `service-*-exits.jsonl` |
| Start failure (the recovery's reason for not starting the system) | the start's note in pstore |
| Sound dropouts (three breaks in a minute) | the home's `incident-last.json`; once a release |
| Bluetooth failure (four links lost to a timeout in one start) | `bluetooth-journal.jsonl`; once a release |
| Wi-Fi failure (three repairs with the network in range) | `wifi-journal.jsonl`; once a release |
| Storage error (ext4 errors, eMMC I/O errors, read-only remount; not a pulled SD card) | ext4 counters, kernel log |
| Manual | *Send Report Now* (asks what went wrong; only a label, every report holds everything) and *Save Report* |

A trigger that fires while no report can be made (the daily limit, a failed build) waits in `reports.json` and is
tried again, three times at most. What is lost anyway is counted there by reason (`lost`) and in each report. When
several fire together the report is named after the most telling one; a kernel warning comes last. A receiver that
does not know a trigger yet answers 400 `trigger`, and the player sends the report under the nearest older name.

A trigger collects at once (the logs are fresh) and queues the report; uploading waits for Wi-Fi and runs at low
priority (the platform's NetworkTransfer workload class), never during an update and never below 15 % battery unless
charging.

## Transport

- `POST https://reports.schulzcode.dev/v1/report`, body = the tar.gz, headers: schema, install ID, report ID,
  SHA-256 of the body. TLS 1.2+ with certificate checks (the same urllib/OpenSSL path as updates), no redirects.
- A build-wide upload key in the header (it is public, inside the firmware; it only keeps random internet traffic
  out). The real protection is the Worker's limits.
- Retry with backoff (5 min, 15 min, 1 h, 3 h, then every 6 h; after a 429 the next UTC day), give up after 3 days;
  a refused report is dropped. Settings shows the last report's state (waiting, sent, couldn't be sent).

## The Worker

- `POST /v1/report` only. Checks: method, path, upload key, `Content-Length` ≤ 2 MiB, gzip magic, schema version,
  install ID format, body SHA-256. Budget in a Durable Object (exact): 100 reports and 40 MiB a day for the whole
  service, 10 a day per install ID, 30 per network (IPv4 address or IPv6 /64). See "Cost review" at the end.
- Stores `reports/YYYY-MM-DD/<install-id>/<report-id>.tar.gz` in a private R2 bucket with small metadata (schema,
  release, trigger, size). It stores no IP address and has no read endpoint.
- R2 lifecycle: delete after 180 days. Request logs off (`[observability] enabled = false`): they would hold IPs.
- The maintainer reads with an R2 API token (S3 API): `tools/reports/fetch.py` downloads new reports to
  `out/reports/` (or a scheduled pull to the home server).
- Code in `tools/reports/worker/` (JavaScript, `wrangler.toml`, unit tests with `node --test`); the owner deploys it
  with `wrangler deploy` in his Cloudflare account.

## The weekly summary

`POST /v1/weekly`: at most 4 KiB of JSON from players that turned on *Weekly Summary*, one per install ID and week
(`weekly/<Monday>/<install-id>.json`), with a budget of its own (100 a day), so it takes nothing from the reports.
Written by `reports/weekly.rs`: the release, hours and mAh per power state, program ends by reason, USB failures and
Wi-Fi repairs by event, lost evidence by reason. A word that is not lower-case letters is left out, so no name can get
in. Players try again a day later after a failure, a week later after 404 (a receiver from before it).

## Player settings and screens

Settings → About & Updates → **Error Reports**: the switch (off by default), *What is sent* (a short list and a link
to the privacy note), the install ID with *New ID*, *Send Report Now*, and the last report's state (queued, sent with
its ID, failed with the reason). Reborn talks to the platform through its existing client (`client::Reply`), like
updates. State: `/data/system/platform/reports.json` (switch, install ID, counters), queue in
`/data/system/platform/reports/`.

User documentation: `docs/ERROR-REPORTS.md` (what is sent, what never is, how to see and delete one's reports by
install ID: a request on GitHub with the ID).

## Further decisions (owner, 2026-10-18: "yes to all")

- Players ask once after updating to the release with error reports ("Help improve Y2Linux by sending error
  reports?" Yes / No); the switch in Settings stays.
- MAC addresses keep their maker part (first three bytes).
- R2 keeps reports 180 days.

## Deployed and cost review (2026-10-19)

The owner deployed the Worker (R2 bucket `y2linux-reports` in EEUR, Standard storage, private: no r2.dev URL, no
custom domain), set the secrets and made a read-only R2 token for `fetch.py`. Checked from the PC: with the key and a
broken body 400 `not_gzip`, a wrong key 403, GET 405, other paths 404; the token lists the bucket and a DELETE is
refused (403). Found missing: the 180-day lifecycle rule (only Cloudflare's default multipart rule).

Owner: "check if its moste secure not only the code but also rate limiting, so that i dont rack up cost in any case?
i have the free tier". Workers and Durable Objects on the Free plan fail past their limits; **R2 bills** past 10
GB-month and 1 M class A operations. The upload key is public (in every image), so an attacker with fresh install IDs
and addresses was bounded only by the KV free tier (1 000 writes a day ≈ 333 reports × 8 MiB ≈ 2.6 GB a day; KV
counters are also not atomic and read stale for up to a minute, so concurrent uploads could overshoot), and 8 MiB
risked the Free plan's 10 ms CPU per request for the hash. Changes:

- **`Quota` Durable Object** (SQLite, Free plan): one exact daily budget, 100 reports and 40 MiB for the whole
  service (× 180 days ≈ 7 GiB < 10 GB), within it 10 per install ID and 30 per network; earlier days deleted. KV is no
  longer used (namespace `RATES` can be deleted). Duplicates are found with an R2 head (class B).
- **2 MiB** per report in the Worker and on the player (`report.BUDGET`; real reports ≈0.5 MB).
- **IPv6 per /64**, since one connection gets a whole /64.
- **`preview_urls = false`** besides `workers_dev = false`.
- Owner steps added to `tools/reports/README.md`: the lifecycle rule (wrangler command), a WAF rate-limiting rule
  (10 requests / 10 s per IP on the hostname, Free plan: one rule), a usage-based billing alert for R2 storage at
  8 GB. Cost table in the README.
- 14 Worker tests (new: budget under 150 concurrent uploads from new IDs and addresses, byte budget with
  incompressible bodies, next-day reset, IPv6 grouping, nothing counted for refused or duplicate uploads).

Build history: [the original plan](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/planning/ERROR-REPORTS-PLAN.md).
