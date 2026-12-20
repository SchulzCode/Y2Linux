# Y2Linux working rules

## Start and finish a change

Read [STATUS.md](STATUS.md) and the linked task. Check both revisions and the original issue, then read the affected module and its tests. Treat historical notes as evidence for their recorded build. Keep each change focused.

Before review, link the task and reproduction, record checks and remaining device work, and update the affected guide. Replace the next action in STATUS.md when it changes. Keep raw diagnostic captures private. Check documentation from the parent directory with `python3 Y2Linux/tools/development/check-docs.py`.

## Existing engineering rules

Before activating, closing or crossing a major milestone boundary, or materially
changing hardware/memory/production scope, repeat the roadmap/gap audit using
real hardware evidence and update the roadmap before proceeding. Follow
[the standing audit procedure](docs/planning/roadmap-gap-audit.md#standing-milestone-boundary-rule).
Do not treat a planning epic as implementation or hardware authorization.

Use targeted validation for localized changes. Reserve broader qualification
for architecture/memory/packaging changes, new hardware subsystems, milestone
qualification and release candidates. A documentation-only audit does not build
or flash anything and does not repeat unchanged source/ROM/recovery provenance.

Preserve the existing configured Git author/committer identity and authenticated
GitHub account. Do not modify identity settings or add model attribution.

Write code to [the coding standard](docs/CODING-STANDARD.md) (platform and Y2Reborn alike): the platform gate
(`tools/development/platform-gate.sh`) must print `GATE OK` before every commit, including its code-quality
ratchet (`tools/development/code-quality.py`), which lets nothing get worse (function and file lengths only warn).
