# One Y2, two repositories

A listener can copy a collection, find an album with the wheel, play it offline with the display off and resume after a restart. Updating the player must preserve the collection and settings.

| Journey | What to protect | What to verify |
|---|---|---|
| Install and update | A bootable system and recoverable user data | First boot, upgrade and rollback on a test device |
| Copy and scan | Files survive USB use and a failed mount | Compare fixture hashes and scan results before and after reconnect |
| Browse | Selection follows the wheel even on long books | Track selected IDs, latency and frame times |
| Listen | Playback survives screen-off and output changes | Check local tracks and streaming separately, with gaps and reconnects |
| Resume | Queue, book position and settings survive restart | Compare saved state after a cold start |

The [feature baseline](docs/FEATURE-BASELINE.md) defines the 1.0 scope. Its frozen build is intentional. Check [contribution rules](CONTRIBUTING.md) and [excluded ideas](docs/NOT-PLANNED.md) before scheduling a request. Route enhancements to G01 for review. A request alone does not expand scope.

Y2Linux owns delivery and shared planning. Y2Reborn owns player interaction and presentation. A report stays where the user filed it until maintainers agree to transfer it.
