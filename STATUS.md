# Y2 maintainer handoff

**Start here after a break.** Check the [published release](https://github.com/SchulzCode/Y2Linux/releases/latest) and its matching tag in both repositories. [Source metadata](tools/production/release.json) describes the checkout. The installed player may differ from both.

## Next investigation · C01

Two first installs stop during “Preparing storage”. Compare the last recorded boot stage for [Linux #187](https://github.com/SchulzCode/Y2Linux/issues/187) and [Reborn #307](https://github.com/SchulzCode/Y2Reborn/issues/307). Five stages share that label. Follow the [triage worksheet](docs/ISSUE_ANALYSIS.md) before proposing a fix. Keep the SD mount regression separate.

**Independent host work** · E01 can start with synthetic audiobook fixtures while device evidence is pending. See the [experiment](docs/PERFORMANCE_PLAN.md).

| Need | Start here |
|---|---|
| Scope and exceptions | [Product](PRODUCT.md) · [Feature baseline](docs/FEATURE-BASELINE.md) |
| Sequence and dependencies | [Roadmap](ROADMAP.md) · [Backlog](BACKLOG.csv) |
| New reports | [Live cross-repository inbox](https://github.com/issues?q=is%3Aissue%20is%3Aopen%20repo%3ASchulzCode%2FY2Linux%20repo%3ASchulzCode%2FY2Reborn) |
| Ownership | [System architecture](docs/SYSTEM_ARCHITECTURE.md) · [Decisions](docs/decisions/README.md) |
| Evidence | [Audit](docs/CODEBASE_AUDIT.md) · [Debt](docs/TECHNICAL_DEBT.md) · [Research](docs/RESEARCH_PLAN.md) |
| Before changing code | [Working rules](AGENTS.md) · [Test strategy](docs/TEST_STRATEGY.md) |
| Older builds | [Archive guide](docs/archive/README.md) |

At handoff, replace the next investigation and link its evidence. Keep version history in release reports. The audit is dated 2026-12-20 and does not advance a hardware milestone.
