# Research register

Run the smallest experiment that can change the next decision. Keep private captures local. Report a negative result with the same detail as a positive one.

| ID | Question | Comparison | Decision |
|---|---|---|---|
| R01 | Where does hardware policy leak? | Trace Reborn device calls against contract fields | D03 assigns each call to one owner |
| R02 | Does work scale with chapter count? | Fixed wheel trace at increasing sizes | E01 selects the measured hot path |
| R03 | Would caching retain too much memory? | Peak and settled RSS across repeated open and close | E02 rejects unbounded growth |
| R04 | Do first installs fail at one step? | Compare last boot stage and rescue reason | C01 combines only identical reproductions |
| R05 | Is failure a decoder or output stall? | Local fixture versus interrupted stream with pending frames counted | C04 separates decoder and sink tests |
| R06 | Does reconnect disturb playback? | Same headset and track with Wi-Fi off and on | E03 records drop count and reconnect latency |
| R07 | What drains the battery? | Matched idle, local playback and connected standby | C05 isolates radio and display effects |
| R08 | Does input wait for drawing? | Timestamp wheel event, selection change and present | E01 separates dispatch from frame delay |
| R09 | Is extracting startup worthwhile? | Trace initialization and failure paths before and after | D02 keeps only behavior-preserving changes |
| R10 | Can a release be reproduced? | Compare both tags, update sequence and artifact inventory | F01 blocks mismatches |
| R11 | Which faults escape tests? | Map confirmed issues to a failing fixture and device check | C07 requires evidence for each resolution |
| R12 | Does a feature belong in core? | Compare offline value and idle cost against baseline | G01 records a scope decision |

## Experiment record

Copy into the linked issue or dated validation report. Record ID, date, both SHAs, hardware revision, fixture digest, command, repetitions, baseline, candidate, variation, failure cases, limitations, decision and follow-up. Link changes of direction in the [decision register](decisions/README.md).
