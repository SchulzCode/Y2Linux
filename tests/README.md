# Tests

| What | How | Notes |
| --- | --- | --- |
| Before every commit | `tools/development/platform-gate.sh` | Must print `GATE OK`. Rust tests, formatting, clippy, code quality, record compatibility, contract with Reborn, host tests |
| Host tests alone | `tools/development/host-tests.sh` | The same module list as the release check, on your computer |
| Release check | `tools/production/tests.sh`, run through `tools/build/run.py` ([building](../docs/BUILDING.md)) | In the locked container, without network or access to a player |
| One module | `PYTHONPATH=.:tests python3 -m unittest tests.test_filesystems -v` | From the repository root |
| Documentation | `python3 tools/development/check-docs.py` | Links, headings and catalogs of both repositories |

- The release check runs the modules listed in `tools/production/tests.sh`. Add a new test there when it guards what ships;
  other modules are for a single subsystem and are run by hand.
- A missing tool is a skip or an environment error, not a pass. `test_filesystems` needs e2fsprogs, dosfstools, exfatprogs and
  mtools. `test_system_update_fallback` needs e2fsprogs and blkid. `test_reborn_splash` needs libdrm's headers and Pillow and
  runs on the packaging computer, not in the container.
- Recorded answers of the platform are in `platform_goldens/`. A change to one is reviewed like a change to the interface.
- Nothing here touches a player. What was tried on one is in the release's
  [report](../docs/DOCUMENTATION_CATALOG.md#release-reports).
