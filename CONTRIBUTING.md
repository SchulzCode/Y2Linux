# Contributing to Y2Linux and Y2Reborn

Thank you for wanting to help. Reborn is an **offline, music-first player**: your own music, found quickly and
played well, with a battery that lasts. Y2Linux and Reborn are in **beta**: until 1.0 the work is making what the
player already does reliable, fast and frugal with the battery. One maintainer reviews every change and tests on real
players, so the rules below keep reviews small enough to read every line. They apply to both repositories.

## The short version

1. **Ask first.** Open an issue (the **Propose a change** form, or the bug report you want to fix) and say what
   you want to change and how. Wait until the maintainer adds the **`approved`** label.
2. **One pull request, one change.** Link the approved issue in the description (`Fixes #123`, or
   `Y2Reborn #123` for the other repository).
3. **Keep it small:** at most **400 changed lines** (recorded test outputs, vendored code, lock files, Markdown and skin folders
   are not counted). Larger work is split into steps agreed in the issue.
4. **Stay inside the [feature baseline](docs/FEATURE-BASELINE.md).** New features wait until after 1.0.

A pull request that skips this is **closed automatically** with a comment saying what is missing. It opens again
by itself when it passes: once the issue it links gets `approved` (in the same repository), or after you edit the
description to link an approved issue. Typo fixes and other changes of at most 20 lines need no issue.

## What is welcome now

- **Fixes:** crashes, hangs, wrong values, playback faults, things that work differently from the guides.
- **Battery:** less drain awake and asleep, with numbers measured on a Y2 before and after.
- **Bluetooth and Wi-Fi:** steadier connections, faster reconnects, fewer drops.
- **Speed:** scanning, browsing, large libraries, work per frame.
- **Skins:** new skins as skin folders, and fixes to existing ones ([how to make one](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/skins.md)).
- **Documentation and tests** for what is already there.

**A program of your own needs none of this.** Apps and start screens are installed beside Reborn and live in your own
repository: [What makes a good app](docs/developer/APP-STANDARD.md), [make an app](docs/developer/APP-GUIDE.md), [submit it to the app store](https://schulzcode.github.io/Y2Reborn/apps/submit.html).

## What is not taken until 1.0

- Changes to the **sound path**: wired output stays 16-bit, 44.1 kHz; no 24-bit, 48 kHz or bit-perfect modes,
  not even as an experimental setting. Some players fail with them (#52, #54), and nobody can test every player.
- New features and integrations: media servers (Navidrome, Jellyfin, Subsonic, Plex), sync, interfaces into
  Reborn for other software, plugins, new video features, podcasts, prototype or hidden screens.
- New settings, new defaults, kernel, charging, sleep and update changes, unless the maintainer asked for them in
  an issue.

The full list, and why, is the [feature baseline](docs/FEATURE-BASELINE.md). Ideas that won't be built at all are in
[NOT-PLANNED.md](docs/NOT-PLANNED.md).

## What a pull request needs

- **Passes CI** (formatting, clippy without a warning, the tests, and the platform gate: `tools/development/platform-gate.sh` prints `GATE OK`;
  for the SDK, tools and documentation `tools/development/tool-tests.py` prints `TOOLS OK`).
- Follows the [coding standard](docs/CODING-STANDARD.md); a new setting follows Reborn's
  [settings map](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/ui/REBORN-SETTINGS-MAP.md).
- **Tested on a Y2** for anything that touches the hardware, sound, power, radios or storage: which build, what you
  did, what you saw (and for battery work the current before and after). Host tests alone do not prove device
  behaviour.
- A description that says what changed, why, and how you tested it (the template asks).
- Changes in both repositories are **one** change: link the two pull requests to each other; their sizes add up.

## AI tools

Using AI tools is fine. You are the author: you have read every line, you can explain why it is there, and you
answer review questions yourself. Say in the pull request that you used one. Pull requests that look generated and
unreviewed (unrelated changes, invented APIs, untested claims) are closed.

## Trusted contributors

After several good pull requests the maintainer may add your GitHub login to `.github/trusted-contributors.txt`.
You then need no approved issue for a Fix or Improve; the size limit and the feature baseline still apply.
