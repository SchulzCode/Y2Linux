# Tests

| What | How | Notes |
| --- | --- | --- |
| Before every commit | `tools/development/platform-gate.sh` | Must print `GATE OK`. Rust tests, formatting, clippy, code quality, record compatibility, contract with Reborn, host tests |
| Everything that needs no build | `tools/development/tool-tests.py` | Must print `TOOLS OK`. SDK, issue bots, report receiver, release and analysis tools, documentation; side by side, and on GitHub with every push |
| On a player, before a release | `tools/development/player-test.py --version 1.0.0-beta.10.3 --restart` | Start, play, sleep and wake, update, restart; prints a table for the release report. The player is connected by USB and a song is paused |
| Host tests alone | `tools/development/host-tests.sh` | The same module list as the release check, on your computer |
| Release check | `tools/production/tests.sh`, run through `tools/build/run.py` ([building](../docs/BUILDING.md)) | In the locked container, without network or access to a player |
| One module | `PYTHONPATH=.:tests python3 -m unittest tests.test_filesystems -v` | From the repository root |
| Documentation | `python3 tools/development/check-docs.py` | Links, headings and catalogs of both repositories |

- A new `test_*.py` runs on GitHub by itself. If it reads kernel sources, images or other build output, name it in
  `needs-build.txt`; then only the release check or a person runs it.
- The release check runs the modules listed in `tools/production/tests.sh`. Add a new test there when it guards what ships;
  other modules are for a single subsystem and are run by hand.
- A missing tool is a skip or an environment error, not a pass. `test_filesystems` needs e2fsprogs, dosfstools, exfatprogs and
  mtools. `test_system_update_fallback` needs e2fsprogs and blkid. `test_reborn_splash` needs libdrm's headers and Pillow and
  runs on the packaging computer, not in the container.
- Recorded answers of the platform are in `platform_goldens/`. A change to one is reviewed like a change to the interface.
- Apart from `player-test.py`, nothing here touches a player. What was tried on one is in the release's
  [report](../docs/DOCUMENTATION_CATALOG.md#release-reports).

## What GitHub does by itself

| When | What | Where |
| --- | --- | --- |
| Every push and pull request | The gate, all of Y2Reborn's checks, the skin and app store tools | `ci.yml`, the same file in both repositories |
| Every push and pull request here | `tool-tests.py` | `tools.yml` |
| The checks fail on main | One issue names the failed step; it closes when they pass again | `main-red.yml`, both |
| Wednesdays | Website, both stores, update index and report receiver are there and correctly signed (`tools/production/online-check.py`); security problems known in our Rust libraries (`tools/development/advisories.py`, exceptions in `advisories-allow.txt`). One issue each, closed by itself | `weekly.yml` |
| A new issue | An answer when it is a common question, similar issues, a topic label | `similar-issues.yml`, both |
| A pull request opens or changes | Closed with an explanation when no approved issue is linked or it is too large | `pr-gate.yml`, both. GitHub blocks its trigger on public repositories unless a rule under Settings → Actions allows it; both have the rule "Pull request gate may start" |

By hand stay: signing and publishing a release, approving skins and apps, answering and closing real reports.
