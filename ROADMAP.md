# Y2 maintenance through 1.0

This plan orders investigations. Only the [standing evidence review](docs/planning/roadmap-gap-audit.md#standing-milestone-boundary-rule) can support crossing an existing milestone boundary. No release date is assumed.

| Phase | Exit evidence | Work |
|---|---|---|
| A · Inventory | Reproducible source map, report classification and explicit unknowns | A01–A03 |
| B · Handoff | Both entry points resolve and the documentation check passes | B01–B02 |
| C · Reliability | First boot, removable media and transfer failures have separate reproductions and regression coverage | C01–C07 |
| D · Boundaries | A measured change preserves behavior and reduces coupling | D01–D03 |
| E · Performance | Repeatable comparison on identical fixtures and device | E01–E03 |
| F · Qualification | Matched tags, clean gates, hardware evidence and rollback record | F01–F02 |
| G · Later scope | Maintainer decision on each candidate after 1.0 | G01 |

Use [the backlog](BACKLOG.csv) to select work. Start with C01. Independent measurements can run alongside triage. Dependencies apply per task. “Recorded” means a dated observation exists. “Review” awaits acceptance. “Ready” means inputs are available. “Blocked” needs evidence or a prerequisite. “Deferred” has no delivery commitment.

Keep live implementation state on the original issue. Link task ID, both revisions and the result in the PR. Change the backlog when prerequisites, scope or acceptance change. For each completed task link proof, check downstream tasks and update [the handoff](STATUS.md).
