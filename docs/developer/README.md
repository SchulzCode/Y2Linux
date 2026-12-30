# Developing for Y2Linux

Status: 2026-12-30.

| I want to | Read |
| --- | --- |
| Make an app | [What makes a good app](APP-STANDARD.md) before you plan it, then [Make an app](APP-GUIDE.md) |
| Copy code that is known to work | [Recipes](APP-RECIPES.md), [the examples](APP-GUIDE.md#8-examples-to-copy-from) |
| Bring music from a server onto the player | [Sync apps](SYNC-APPS.md) |
| Put an app into the store | [Store rules](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/APP-STORE.md), [submit](https://schulzcode.github.io/Y2Reborn/apps/submit.html) |
| Use another language, or make a start screen | [Programs](PROGRAMS.md), the contract underneath |
| Change Y2Linux or Reborn | [Contributing](../../CONTRIBUTING.md), [coding standard](../CODING-STANDARD.md) |
| Use the platform's other interfaces | This page |

## Start here

Y2Linux runs native Linux applications on 32-bit ARMv7 (Cortex-A7, hard-float).
Y2Reborn is the first-party player and a useful example of consuming platform
interfaces. The platform is implemented in Rust; clients need not be Rust if
they communicate through the CLI's JSON interface.

- [Platform architecture and API](../architecture/platform-api-v1.md)
- [Command inventory](../../platform/CONTRACT.md) and [machine-readable inventory](../../platform/contract.json)
- [Canonical Rust types](../../platform/crates/y2p-contract/src/lib.rs)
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

An installed app runs isolated, with the permissions its manifest names ([who a program runs
as](PROGRAMS.md#who-a-program-runs-as)). A program with `full_access`, a start screen, or a binary you start from a shell
runs as root: do not run one you don't trust.

## The SDK

[`sdk/`](../../sdk) is the SDK for programs of your own in C and C++: screen, buttons, ready-made pages, sound, internet and files, a
simulator and the tool `y2app`, with examples.
[PROGRAMS.md](PROGRAMS.md) says how they are packed, installed and ended, and how they share the player with Reborn
(one program is in front at a time). For everything else use the CLI above. Its commands can still change between
releases; the program interface has a number (`api` in the manifest) and refuses what it doesn't know. No WASM runtime
and no plugins inside Reborn are planned. Apps reach players through [the app store](https://schulzcode.github.io/Y2Reborn/apps/).

Before changing the SDK, check the current command parser, operation handlers,
socket permissions, record schemas, Reborn callers and golden tests together.
Validate examples on the matching device release. See the
[coding standard](../CODING-STANDARD.md).
