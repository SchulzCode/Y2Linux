# Local video import API v1

This opt-in interface lets an independent Linux process hand finished local videos to
Reborn. The current proposal requires paired Y2Linux and Y2Reborn changes. Its wire
types are in `platform/crates/y2p-contract/src/media_sdk.rs`.

## Enable and install

On a development device running a Reborn build with the media SDK, the owner
administrator assigns the app a dedicated Unix user and grants it membership in a
local media-import group. Use the group's numeric GID in the following example,
where `1234` stands for that GID. Run the setup as the owner administrator after
`/data` has mounted.

```sh
umask 077
printf '%s\n' '{"group":1234}' > /data/reborn/state/media-sdk.json
chmod 0600 /data/reborn/state/media-sdk.json
```

Restart Reborn using the development device's normal service procedure. The
settings file and its state directory must be owned by the service account. The
socket is `/run/y2-media-sdk/media.sock` with mode `0660` and its parent has
mode `0710`. A client runs with its assigned UID and group. Linux applies access
at connection time, and Reborn gets the UID from peer credentials. All clients
running under the same UID share one import namespace, so use separate UIDs for
apps that should not share it. Core platform and Reborn control sockets retain
their existing access rules.

To disable the endpoint, remove the settings file and restart Reborn. To
uninstall the example, remove its executable and revoke its media-group access.
The owner can remove any unwanted imports through the normal library and media
management tools. Disable the endpoint before retiring and recycling an app UID.

## Protocol

Connect to the Unix stream socket for each request. Send a UTF-8 JSON object
followed by LF. The entire header takes at most 1,024 bytes. For `import`, send
exactly the declared number of raw bytes after the header and finish by
half-closing the write side. Read one newline-terminated JSON reply and close
the connection. Field order is immaterial. Unknown request fields fail
validation. Check the response version before acting on its result.

| Operation | JSON request at version 1 | Successful `result` |
| --- | --- | --- |
| Find supported formats | `{"version":1,"command":{"op":"formats"}}` | `{"status":"formats","formats":["mp4_h264_aac"],"max_bytes":67108864}` |
| Import | `{"version":1,"command":{"op":"import","id":"sample","bytes":12345}}` | `{"status":"imported"}` |
| Queue library rescan | `{"version":1,"command":{"op":"rescan"}}` | `{"status":"rescan_queued"}` |
| Check import state | `{"version":1,"command":{"op":"status","id":"sample"}}` | `{"status":"import_status","state":"indexed"}` |

The response wraps the shown result as `{"version":1,"result":{...}}`.
`status` returns `missing` if the caller's import is absent, `pending` if the
file has been published but the current video catalog does not contain it, and
`indexed` when Reborn has published a matching Videos entry. A queued rescan
is asynchronous. Check state at a modest interval with an overall deadline.

IDs contain 1 to 48 lowercase ASCII letters, digits, hyphens, or underscores,
starting with a letter or digit. The broker derives the filename from the peer
UID and ID under the active internal library's `Imports` directory. Clients
send bytes instead of a source or destination path. The broker checks the
container's declared box lengths and the existing media probe's codec result.
Only completed H.264/AAC MP4 files with explicit box lengths are accepted.

An upload takes at most 64 MiB. The service processes one request at a time,
has a two-second header deadline and a 60-second transfer deadline, and spaces
accepted rescan requests at least 15 seconds apart. It allows at most 64
entries and 1 GiB in `Imports`, keeping the greater of 96 MiB and 10% of the
filesystem free at upload admission. A partial upload uses a reserved staging
name that the library scanner does not index. Reborn publishes the finished
file atomically without replacing an existing file.

### Errors

Errors have result shape `{"status":"error","code":"invalid_id"}`. Treat
unknown codes as errors.

| Code | Meaning or action |
| --- | --- |
| `unsupported_version` | Use a mutually supported wire version. |
| `invalid_request` | Check header framing, keys and types. |
| `invalid_id`, `invalid_length` | Check the ID and the size reported by `formats`. |
| `incomplete`, `unsupported_media` | Check the delivered bytes and the source format. |
| `exists` | The ID is already occupied. Use `status` after an uncertain retry. |
| `storage_unavailable`, `storage_full` | Check the internal media mount or ask the owner to free space. |
| `busy`, `player_unavailable` | Retry with bounded delay. An existing scan, sleep preparation or player startup can cause a temporary rejection. |
| `io` | The filesystem operation failed. Use `status` to resolve an uncertain publish result. |

An absent socket or permission-denied connection is a local OS error. An
interrupted upload does not invalidate an existing import. Version 1 provides
no playback, deletion, foreground, radio or power commands and creates no
wake or network lease.

## Run the example

The Rust CLI streams a finished local file, asks for a rescan and waits for it
to appear in the catalog. Use a video you created or are authorized to import.
In a host development setup, Reborn's headless socket under the scratch data
directory can be selected with `Y2_MEDIA_SOCKET`.

```sh
cd platform
cargo build --locked -p y2-media-import-example
./target/debug/y2-media-import-example sample.mp4 sample
```

For Y2, use the pinned Rust toolchain and the ARM hard-float linker and sysroot
from your Y2Linux Buildroot SDK. Set
`CARGO_TARGET_ARMV7_UNKNOWN_LINUX_GNUEABIHF_LINKER` to the SDK's
`arm-buildroot-linux-gnueabihf-gcc` before building.

```sh
cd platform
cargo build --locked --release --target armv7-unknown-linux-gnueabihf \
  -p y2-media-import-example
file target/armv7-unknown-linux-gnueabihf/release/y2-media-import-example
```

Transfer the executable to the development device outside the firmware and run
it as the assigned ordinary user. Select the resulting item in Reborn's Videos
shelf to play it.
