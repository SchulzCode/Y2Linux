# Prioritized maintenance work

| Order | Evidence and risk | Smallest useful change | Stop condition |
|---|---|---|---|
| 1 · C01 | Several boot failures look identical on screen | Map stage to existing log evidence before changing the splash | If telemetry is missing, design a bounded diagnostic separately |
| 2 · E01 | Large book pages build chapter rows and may reconstruct listening state | Count calls and allocations during a wheel trace | Stop if time is dominated by storage or drawing |
| 3 · D01 | Startup assembles several services in one function | Capture initialization order, ownership, failure cleanup and shutdown paths | Keep the current ownership if extraction adds shared mutable state |
| 4 · D03 | [Porting report](https://github.com/SchulzCode/Y2Reborn/issues/260) flags hardware assumptions | Map each call to a platform capability or player policy | No additional hardware commitment |
| 5 · D02 | Startup mixes service setup with first-frame work | Trial one isolated startup helper after D01 | Reject any change in events, cleanup or first-frame behavior |
| 6 · F01 | A green PR can refer to a different companion revision | Keep both SHAs with validation output | Recheck after either SHA changes |

The [quality ratchet](../tools/development/code-quality.py) reports length warnings separately. Do not refresh its baseline to hide a regression. Record the before/after metric and revert a refactor that cannot demonstrate its benefit.
