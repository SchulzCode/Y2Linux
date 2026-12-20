# System boundaries

```mermaid
flowchart TD
  Boot["initramfs"] --> Root["Root and data mounts"]
  Root --> P["Platform services"]
  Root --> App["Reborn runtime"]
  App --> U["UI, library and playback"]
  App --> C["reborn-platform"]
  C --> T["y2p-contract records"]
  T --> P
  P --> R["y2-radiod"]
  P --> S["Storage and updates"]
```

| Fault surface | Start tracing | Handoff |
|---|---|---|
| First boot | [Early init](../initramfs/production/init) emits stages and checks partitions | [Splash renderer](https://github.com/SchulzCode/Y2Reborn/blob/main/crates/reborn-ui/src/boot.rs) translates several stages to one label |
| Removable media | [Storage commands](../platform/crates/y2-platform/src/commands/storage) and [shared media records](../platform/crates/y2p-core/src/storage_media.rs) | Confirm mount before debugging the library |
| Bluetooth | [Radio service](../platform/crates/y2-radiod) and [daemon design](architecture/radio-daemon.md) | Compare connection state with the selected Reborn output |
| Updates | [Update service](../platform/crates/y2-platform/src/commands/service/update) | Match sequence, build and result before considering a retry |
| Player | [Runtime](https://github.com/SchulzCode/Y2Reborn/tree/main/app/reborn/src) | Follow input, event handling, model, draw and output separately |

[Platform inventory](../platform/CONTRACT.md) describes the CLI and persisted formats. Edit shared types in [y2p-contract](../platform/crates/y2p-contract) and sync via [release.py](../tools/production/release.py). Check old records and both sides of the reader contract. For a coordinated change, make the producer compatible with existing readers first and test the proposed pair explicitly.
