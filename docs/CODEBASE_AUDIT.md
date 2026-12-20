# Source audit · 2026-12-20

Inspected [Linux 3447c91](https://github.com/SchulzCode/Y2Linux/commit/3447c914066a850330c395c2933fbbb841153bb9) and [Reborn 49c05d3](https://github.com/SchulzCode/Y2Reborn/commit/49c05d3b92ff4b8a8fd7bf6686d41b234076a790). The [release report](validation/Y2-LINUX-1.0-BETA-9.3.71.md) covers baseline-324. This is a source inventory and targeted review. No installation, runtime profile or hardware qualification is implied.

| Reproduce at those revisions | Linux | Reborn |
|---|---:|---:|
| Tracked Rust files under platform/crates or app and crates | 314 | 258 |
| Markdown under docs | 535 | 66 |
| Pages in the original documentation check | 538 | 76 |
| Original check findings including repeated links | 196 | 5 |
| Open issues at review | 17 | 40 |

Count tracked sources with `git ls-files 'platform/crates/*.rs'` or `git ls-files 'app/*.rs' 'crates/*.rs'` and pipe to `wc -l`. Use `git ls-files 'docs/*.md'` for documentation. The checker includes additional pages.

## What changes a maintenance decision

1. The Linux documentation index claimed Beta 8.22 and the state log called 9.3.24 latest. Reborn's index named Beta 9.0. Use the paired tags and release report for published behavior. The [scope baseline](FEATURE-BASELINE.md) deliberately stays frozen.
2. Five splash phases share a label. [First-boot triage](ISSUE_ANALYSIS.md) needs stage evidence before a common fix.
3. Reborn's main_loop.rs spans 2,363 lines including blanks. The run function occupies lines 33–589 at this revision. A separate pass method already sequences workers, input and events. Preserve the existing split. The library root includes tests, so raw size overstates production complexity.
4. The [workflows](../.github/workflows/ci.yml) check the edited checkout with the companion main. Two unmerged contract edits need an additional paired run.
5. The [release report](validation/Y2-LINUX-1.0-BETA-9.3.71.md) records stream recovery tests and leaves the screen-off radio trial open. E03 carries this forward.

## Verification at the audit revisions

- The original Reborn formatting check reported differences in playback/output.rs, screens.rs, skin/draw.rs, skin/tests.rs and UI tests. Keep formatting cleanup separate from runtime changes.
- The joint quality ratchet and Reborn Clippy passed locally. The platform suite reached 560 passes, 60 permission errors and one ignored test in the first failing target. Socket creation was denied in the review environment.
- Reborn workspace tests with FFmpeg 9.0.2 recorded 1,109 passes, 18 failures and 11 ignored. Failures included socket permissions, a private D-Bus startup failure and a graphics presentation timeout assertion. Recheck graphics independently on a normal runner.
- No production source changed during this audit. Consult the CI run for the proposed revisions separately.

## Limits

The inventory excludes vendored Rust from counts. It does not establish line coverage, identify all unreachable code or measure device latency. Trace candidate unused paths through build flags, release scripts and recovery before deletion. Hardware reports apply to their exact devices and revisions.
