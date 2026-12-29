# The platform in Rust

Until October 2026 the platform service was Python. It was ported and then rewritten as ordinary Rust; since Beta 9.0 the
player has no Python. Tools on the computer (build, release, report reading) stay Python.

## Why

Measured on a player (28 and 29 October 2026):

| | Python | Rust |
| --- | --- | --- |
| Memory of the four services | 35.0 MB PSS | 4.6 MB PSS |
| Processor time, awake and idle | about 92 s an hour | 19.6 s an hour, with Wi-Fi on |
| `status --reborn --pss` | 1.49 s | 0.48 s, nearly all of it in Reborn's own answer |
| System files | 130 MB | 111 MB |

## Layout

`platform/` is one Cargo workspace with vendored crates and the same pinned toolchain as Reborn.

| Crate | Job |
| --- | --- |
| `y2p-contract` | Types of every record the platform shares with Reborn. Lives here; `release.py sync-contract` copies it to Y2Reborn, and a release build refuses a difference |
| `y2p-core` | Paths under a test root, atomic JSON, commands with deadlines, locks, clocks |
| `y2-platform` | The service and command line: power, sleep, storage, network, updates, reports, programs |
| `y2-radiod` | The [radio daemon](../architecture/radio-daemon.md) |

## Rules that stay

1. **Reborn and the platform change together.** Commands, exit codes, field names, value types and reason texts are a
   contract ([CONTRACT.md](../../platform/CONTRACT.md), checked against recorded answers in both repositories).
2. **`/data` survives an update and a rollback.** An older release must read what a newer one wrote: fields may be added,
   never renamed, removed or retyped. `tools/development/record-compat.py` checks it.
3. **Critical paths keep their decisions**: updates and recovery, sleep entry and wake, low battery and shutdown, SD card
   repair and mounting, boot order. A change there is a commit of its own with its own test on a player.
4. **A broken record is handled once, as a whole**: a default or a refusal with a stable reason, never a crash.

Development scripts that need Python on the player can't run any more; they are marked in their first lines.

History: [port](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/planning/PLATFORM-RUST-PORT-PLAN.md), [refactor](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/planning/PLATFORM-RUST-REFACTOR-PLAN.md),
[idiomatic Rust](https://github.com/SchulzCode/Y2Linux/blob/docs-archive-2026-12/docs/planning/PLATFORM-RUST-IDIOMATIC-PLAN.md).
