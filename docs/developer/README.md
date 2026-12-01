# Developing for Y2Linux

Status: preliminary developer documentation, 2026-11-29. A separately
distributed SDK, third-party permission policy, application installer and
application lifecycle are not yet established. This guide describes existing
interfaces and the proposed direction, not a new supported plugin API.

## Start here

Y2Linux runs native Linux applications on 32-bit ARMv7 (Cortex-A7, hard-float).
Y2Reborn is the first-party player and a useful example of consuming platform
interfaces. The platform is implemented in Rust; clients need not be Rust if
they communicate through the CLI's JSON interface.

- [Platform architecture and API](../architecture/platform-api-v1.md)
- [Command inventory](../../platform/CONTRACT.md) and [machine-readable inventory](../../platform/contract.json)
- [Canonical Rust types](../../platform/crates/y2p-contract/src/lib.rs)
- [Proposed local video import API and example](media-sdk-v1.md)
- [Build instructions](../BUILDING.md)
- [Reborn development instructions](https://github.com/SchulzCode/Y2Reborn/blob/main/readme.md)

## Inspect a running device

From an authorized development shell, begin with read-only observations:

```sh
y2-platform --help
y2-platform status --help
y2-platform status system
y2-platform status power
y2-platform status storage
y2-platform status wifi
y2-platform capabilities
y2-platform health
```

JSON is the default for these observations. Health exit status 1 can represent
a valid FAILED health record, not a transport failure. Argument errors return
exit 2. Inspect schema and state separately; unavailable observations are not
zero. Do not poll expensive diagnostics continuously.

## Native client example (Rust)

This host-side source example illustrates calling a read-only operation on the
device; it requires serde_json and is not a packaged SDK. For a production
client, use bounded output and a deadline rather than the simple blocking
call shown here, and prefer the shared contract types where available.

```rust
use std::process::Command;

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let output = Command::new("/usr/sbin/y2-platform")
        .args(["status", "power"])
        .output()?;
    if !output.status.success() {
        return Err("platform status failed".into());
    }
    let value: serde_json::Value = serde_json::from_slice(&output.stdout)?;
    if value.get("schema").and_then(|v| v.as_str())
        != Some("org.y2linux.status/v1")
    {
        return Err("unexpected platform schema".into());
    }
    println!("{}", serde_json::to_string_pretty(&value)?);
    Ok(())
}
```

## Build and compatibility

Use the matching Y2Linux Buildroot cross-toolchain and sysroot for native
ARMv7 hard-float binaries. Reborn's target is
`armv7-unknown-linux-gnueabihf`; its
[cross-build script](https://github.com/SchulzCode/Y2Reborn/blob/main/tools/build/cross.sh)
is an example, not a general-purpose app packaging tool. Match the device's
installed release and native library versions. Host or emulator testing does
not replace device testing for display, audio, power or radio behavior.

## Interface boundaries

| Interface | Current developer guidance |
| --- | --- |
| Status, capabilities, health | Starting candidates for documented observation interfaces; access depends on installed permissions. |
| Radio daemon | Existing root-only socket; not a public unprivileged control API. |
| Sleep, shutdown, updates, storage repair, resets | Privileged/lifecycle-sensitive; not recommended for independent applications without an explicit reviewed integration. |
| Reborn UI, playback and direct device access | Internal implementation, not a stable extension ABI. |
| Runtime and persistent records | Consult the contract; do not write internal records directly or assume filesystem paths grant access. |

Native execution does not sandbox third-party code. Do not run untrusted
binaries as root or bypass the platform's device ownership.

## Proposed SDK direction

Reuse the existing CLI and canonical contract types before adding new
abstractions. Candidate deliverables are version-matched cross-build guidance,
small client helpers with deadlines and output limits, typed examples, and a
reviewed list of supported interfaces and permissions. The public compatibility
policy, privilege boundary, distribution method and coexistence with Reborn
remain design decisions. No WASM runtime, plugin manager or community plugin
store is currently planned.

Before publishing an SDK, check the current command parser, operation handlers,
socket permissions, record schemas, Reborn callers and golden tests together.
Validate examples on the matching device release. See the
[coding standard](../CODING-STANDARD.md).
