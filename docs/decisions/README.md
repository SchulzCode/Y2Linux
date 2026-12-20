# Decisions and review triggers

| ID | Status | Choice and cost | Reconsider when |
|---|---|---|---|
| 001 | Existing | [Both tags](../../readme.md) identify one release. Separate histories require a paired test. | A release cannot be reconstructed from its pair |
| 002 | Existing | [Shared records](../../AGENTS.md) originate in Linux. Reborn carries a synced copy. | A compatibility test fails or manual drift recurs |
| 003 | Existing | [Feature scope](../FEATURE-BASELINE.md) limits growth before 1.0. Requests may wait. | Maintainers explicitly change scope |
| 004 | Proposed | Track common tasks in Linux, keep original issue ownership. Cross-repo navigation costs an extra click. | Triage misses new reports or conflicting queues appear |
| 005 | Proposed | Profile chapter construction before introducing another cache. A cache needs invalidation on marks and library changes. | [E01](../PERFORMANCE_PLAN.md) identifies a different bottleneck |

For a new entry record the date, owner, alternatives, evidence link, trade-off and reversal condition. Keep superseded entries with a link to their replacement.
