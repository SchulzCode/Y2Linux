# Verification by change

Keep Y2Linux and Y2Reborn beside each other. Record both SHAs, host, toolchain and exact command. Follow [AGENTS.md](../AGENTS.md) and the [coding standard](CODING-STANDARD.md). A failed or unavailable check stays visible.

```sh
# From the directory containing both repositories
python3 Y2Linux/tools/development/check-docs.py
python3 Y2Linux/tools/development/code-quality.py
(cd Y2Reborn && cargo fmt --all --check && cargo clippy --workspace --all-targets -- -D warnings && cargo test --workspace --no-fail-fast)
(cd Y2Linux && tools/development/platform-gate.sh)
```

Use the [CI prerequisites](../.github/workflows/ci.yml) for native libraries and the pinned FFmpeg. The platform gate formats sources, checks ARM, runs tests and goldens, compares records and exercises the Reborn reader when the sibling exists. Inspect the diff after running it.

| Change | Host regression | Device evidence |
|---|---|---|
| Startup | [Boot order tests](../tests/test_boot_order.py) and [splash tests](../tests/test_reborn_splash.py) | Last successful stage, first install and upgrade separately |
| Storage | [Production storage](../tests/test_production_storage.py) and [recovery](../tests/test_storage_recovery.py) | Spare media, transfer integrity, reconnect and rescan |
| Playback | Empty network buffer versus stuck output with queued samples | Local track, stream beyond the reported three minutes screen-off, Bluetooth reconnect |
| Library and UI | Selection ID, row boundaries, delayed chapter marks | [Long-book protocol](PERFORMANCE_PLAN.md) |
| Contract | Old records, typed readers and matched pair | Existing settings and queue survive upgrade |
| Candidate | [Release composition](../tests/test_release_composition.py) and [privacy](../tests/test_release_privacy.py) | Approved device campaign including rollback and retained data |

## Completion

Link the report and task, reproduce before the change, add a regression case, review the diff, attach checks and list untested hardware. Update affected guides and handoff. A release needs explicit hardware evidence and the standing milestone review. A passing host suite alone cannot qualify a device.
