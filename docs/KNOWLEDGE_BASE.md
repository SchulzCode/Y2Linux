# How the documentation is kept

Two repositories describe one product: Y2Linux (the system) and [Y2Reborn](https://github.com/SchulzCode/Y2Reborn)
(the player, the website and the stores). Their documentation says what is true **now**. History lives in Git.

## Where things go

| Kind of page | Place | Rule |
| --- | --- | --- |
| Guides for people who use the player | `docs/*.md` | Paths stay: releases, issue forms and the website link to them |
| What works today, and what is open | [CURRENT_PLATFORM_STATE.md](CURRENT_PLATFORM_STATE.md) | Rewritten at a release, never stacked |
| One line for each release | [CHANGELOG.md](CHANGELOG.md) | Added at a release |
| Release reports | `docs/validation/` | Kept for the releases that are still on GitHub (ten) |
| Interfaces and contracts | `docs/architecture/`, `docs/developer/`, [platform/CONTRACT.md](../platform/CONTRACT.md) | Change together with the code |
| Why a feature is built as it is | `docs/design/` | A finished plan moves here from `planning/` |
| Hardware findings | `docs/knowledge/`, starting at [hardware.md](knowledge/hardware.md) | Name the evidence |
| Open work and scope decisions | `docs/planning/` | A plan that is done or dropped leaves this folder |

A page that is no longer true is corrected or deleted. Session notes, handoffs, build receipts and raw captures do not
belong in the repository; a finding from them goes into the page it concerns.

## The archive

Everything removed in the clean-up of December 2026 (bring-up records, about 135 older release reports, old plans, raw
evidence) is at the tag [`docs-archive-2026-12`](https://github.com/SchulzCode/Y2Linux/tree/docs-archive-2026-12/docs).
Links into that tag are sources for a finding. What such a page calls "current" or "next" was true on its own date.

## What counts as evidence

1. A result on a player, with the exact build.
2. The source and configuration that ship.
3. Host tests and offline checks, for what they check.
4. Research on the stock firmware and donor sources.

Say which one a statement rests on. Implemented is not the same as tried on a player; name what was not tested.
Keep measured, estimated and configured values apart.

## Before committing

- List a new page in the [catalog](DOCUMENTATION_CATALOG.md) and run `python3 tools/development/check-docs.py`: it checks
  links, headings and the catalogs of both repositories.
- Before a milestone or a change of hardware, memory or production scope, follow the
  [standing audit rule](planning/roadmap-gap-audit.md#standing-milestone-boundary-rule).
- A documentation change builds and flashes nothing.
- Keep `out/`, private captures, user reports, keys, firmware and calibration data out of the repository.
