# Platform API v1

> Source-contract overview, reviewed 2026-11-29. This describes the existing
> platform interfaces, not a released third-party SDK or a guarantee that every
> internal operation is available to unprivileged applications.

## Architecture and entry points

Since 2026-10-29 the platform implementation is native Rust. Reborn is a
separate native ARMv7 application, not the platform itself. The principal
interfaces it consumes are:

| Interface | Purpose | Reference |
| --- | --- | --- |
| `/usr/sbin/y2-platform` | Versioned JSON observations and platform operations | [CLI source](../../platform/crates/y2-platform/src/cli.rs), [contract inventory](../../platform/CONTRACT.md) |
| `/run/y2/radiod.sock` | Root-only, newline-delimited JSON radio requests, replies and state subscriptions | [Radio daemon](radio-daemon.md), [typed protocol](../../platform/crates/y2p-contract/src/radiod.rs) |
| Runtime state records | Selected device state, including power and radio state | [Contract inventory](../../platform/CONTRACT.md) |
| `y2p-contract` | Shared Rust record types and schema identifiers, canonical in Y2Linux | [Source](../../platform/crates/y2p-contract/src/lib.rs) |

The platform owns device operations; Reborn also uses native Linux interfaces
where appropriate. The platform is not a general-purpose application sandbox,
GUI toolkit or playback plugin API. See Reborn's
[platform client](https://github.com/SchulzCode/Y2Reborn/blob/main/crates/reborn-platform/src/client.rs)
and [platform modules](https://github.com/SchulzCode/Y2Reborn/tree/main/crates/reborn-platform/src)
for current first-party usage.

## Contract and compatibility

The platform API version is 1; the feature contract version is 2. The canonical
Rust contract is copied into Reborn by `release.py sync-contract`; release
builds check equality. The installed contract marker is
`/etc/y2linux/platform-contract` (`y2-platform-v1`).
The [machine-readable inventory](../../platform/contract.json) describes CLI
arguments and operation contracts; the [parser](../../platform/crates/y2-platform/src/cli.rs)
is authoritative for accepted arguments. The inventory originated during the
Python-to-Rust port and individual entries must still be checked against source.

Clients should pass argument vectors without a shell, bound execution time and
output, validate the expected schema, tolerate unknown additive fields and
treat absent or malformed required data as unavailable. Argument errors exit 2
with usage on stderr; operational failures may have command-specific JSON
shapes. A health response with exit 1 can be valid evidence of failed health.
Not every subcommand returns JSON (some internal helpers stream output or emit
shell tokens). Reborn's own JSON client uses a 1 MiB output limit and
operation-specific deadlines; this is client policy, not a universal API limit.

## Developer use and scope

Start with the read-only observation interfaces below. Mutating operations,
radio control, sleep, updates, storage repair and resets require explicit
permission and lifecycle review. Do not infer third-party access merely from
Reborn's ability to call them. See the [developer guide](../developer/README.md)
for discovery, examples and the proposed SDK direction.

The former [WASM plugin design](../planning/PLUGINS-PLAN.md) is historical
planning, not an active implementation roadmap.

## Observation and subsystem semantics

<!-- knowledge-base-scope: source-contract; baseline02-sync 2026-10-03 -->

### Historical Baseline02 CPU-idle interface

API v1 remains unchanged; clients ignore unknown added keys.
`y2-platform cpu-idle-policy start|stop` selects the existing qualified CPU0 C3
controls. Boot init calls start once; stop quarantines C3 for the current boot
and prevents another start from overriding the owner. It does not change C1/C2,
force topology/frequency or bypass entry guards.

`y2-platform status cpu` adds `idle_completion.C3.boot_policy`, read from
`/run/y2/cpu-idle-policy.json`, schema `org.y2linux.cpu-idle-policy/v1`.
It reports boot ID, policy, Enabled / Skipped / Failed / Disabled, reasons,
budget/state readbacks and rollback errors when present. Absent evidence is not
successful activation. Capabilities may enable qualified DORMANT policy while
current-image physical qualification remains false: preceding UART01 proves the
architecture, Baseline02 automatic cold boot is NOT_RUN.

The qualification harness explicitly arms the existing RGU backstop for bounded
C3 trials; ordinary status collection does not arm it. Full system suspend is a
separate gate. [Power ownership](platform-power-v1.md),
[Baseline02 receipt](../validation/Y2-BASELINE-02.md),
[UART01 hardware](../validation/Y2-CPU-C3-UART-PHYSICAL.md).


<!-- knowledge-base-scope: source-contract -->
> **Source-contract scope.** This page describes software ownership and
> interface behavior. See [current state](../CURRENT_PLATFORM_STATE.md) for the exact latest image
> and physical limits; implemented or enabled does not mean qualified.

The machine interface is `y2-status --json` (or `y2-platform status`),
`y2-health --json`, and `y2-platform capabilities`. JSON is the default; the
`--json` flag is accepted for explicit clients. Schema names carry `/v1`.
Unknown added keys must be ignored. Missing measurements are `null`, empty
collections mean no interfaces observed, and neither implies a measured zero.
`y2-status cpu|memory|thermal|power|storage|wifi|bluetooth|system|audio|usb|readiness`
selects one section while retaining record identity. Rescue keeps a separate
minimal shell status tool, usable without Y2ROOT or Python.

Each record includes UTC wall timestamp, monotonic nanoseconds, boot ID, Linux
commit, Reborn commit when packaged, kernel, rootfs release, build ID, workload,
parameters, units, result, failure and evidence level. Wall time is not trusted
merely because it is formatted as UTC. Source identity comes from the installed
build receipt. Observation does not promote a release's evidence level.

CPU times, frequency and idle residency, IRQs, context switches, VM and block
counters are cumulative. `--interval 0.1` through `10` samples CPU deltas; without
an interval utilization is null. Guests are not double-counted. Counter reversal
or a newly online core has no utilization sample. PSS is opt-in:
`y2-status memory --pid PID --pss`. KiB, kHz, microseconds, microvolts,
microamps and millicelsius are identified in the response. Charge limits are
configured values, never inferred net battery current, SOC or pack temperature.

Storage reports one exact mount, controller, UUID, boot-scoped mount generation
and filesystem space. A surviving mountpoint is not a source. Missing block
identity, stacked mounts, a mismatched internal UUID, read-only mounts and missing
statvfs are distinct errors. Clients must recheck UUID and generation before
destructive reconciliation. Free-space policy is Normal / LowSpace /
CriticalSpace / ReadOnlyRisk / Failed / Unavailable. Low is below max(96 MiB,
10%); critical is below max(32 MiB, 5%) or no free inodes. These are software
capacity reserves, not qualified capacity/performance claims. This interface
does not automatically delete any files.

Readiness is Ready / Starting / Degraded / Failed / Unavailable. Wi-Fi's detailed
state separately reports Off / Starting / Scanning / Associating / Authenticated /
AcquiringIP / Online / Failed. Online requires authentication, an address, default
route and a successful DNS probe younger than 120 seconds, on the same boot,
address and association. Configured DNS servers and a live PID cannot establish
Online. Connection owners are wpa_supplicant (Wi-Fi association) and `y2-radiod` (Bluetooth and both radios'
power, [radio-daemon.md](radio-daemon.md)).
Unavailable Bluetooth observation remains explicit until the D-Bus observer is
installed; codec requests must never be interpreted as negotiated output.

Capabilities distinguish implemented, enabled and qualified. Enabled radio
preferences are resolved at query time. Physical evidence for an older narrow
profile is named separately; current image qualification is false until the
owner supplies matching evidence. Driver support does not enable USB host,
deeper idle, optional codecs, high-resolution audio, low-battery thresholds or
automatic BOOTIMG updates.

`y2-health` checks identity, space, filesystem error counters, nodes, sensors,
USB and service readiness. It returns OK / DEGRADED / FAILED / UNAVAILABLE with
per-check reasons; exit 1 means a failed check. `--full` adds bounded ALSA and KMS
capability queries; it does not play audio, change display modes, connect radios
or invoke physical actions. Additional explicit scratch tests use the benchmark
contract. Interface presence is a narrow observation, not physical qualification.

Boot stages retain initramfs, discovery, preflight, fsck, mounts and switch_root
timing in `/run/y2/boot-stages.jsonl`. A durable, bounded eight-boot journal in
`/data/system/platform/boot.json` retains identity, count, last stage, previous
boot ID and orderly-shutdown marker. Three unclean predecessors recommend
recovery; no automatic reboot follows. An unclean record does not distinguish
power loss, panic, reset or removal of power. Watchdog sysfs and pstore inventory
are observations only; no AP watchdog is armed and no RAM region is reserved.
Failures before validated writable data cannot be promised persistent retention.

The platform implementation is native Rust. Files are size-bounded, PID requests capped at 32, and subprocesses
have output caps and deadlines. A kernel task stuck in uninterruptible I/O cannot
be made time-bounded by a userspace timeout. Full status is an on-demand tool,
not a high-frequency polling daemon; benchmark records include collection cost.

`--reborn --pss` observes the current service PID/start-time and bounded Reborn
metrics; collection follows restarts as separate memory series. Boot evidence is
captured before the current logger starts. Status contains only previous-log
metadata/hashes, while `y2-platform boot-evidence` is private owner retrieval.
Kernel taint and actual CONSYS status are observations; no kernel warning count
or packet-loss number is synthesized from log text or application XRUNs.

The [owner qualification plan](../validation/PLATFORM-V1-OWNER-QUALIFICATION.md)
uses `tools/host/qualify.py`: local plan by default, explicit readonly USB
collection, exact source-pair matching, bounded gaps and no automatic hardware
actions. Capture completion and qualification acceptance are separate states.
