# Logging standard: Y2Linux and Y2Reborn

An error report has to answer why something failed without asking its owner. These are the rules every service and
subsystem follows, and what each writes today. Reborn's own table:
[logging.md](https://github.com/SchulzCode/Y2Reborn/blob/main/docs/architecture/logging.md).

## Rules

1. **A failure says why.** The step, the reason as a fixed word, the native code (errno, status, signal), and what it
   was doing. "Failed" alone is not a log line.
2. **It survives the restart** that often follows: a journal below `/data`, not only `/run` or `/tmp`.
3. **It is bounded.** `commands/journal.rs` keeps two files of a fixed size; nothing appends without a limit.
4. **It reaches the report.** A journal is in `FILES` (`reports/build/sources.rs`) or it does not exist for anyone.
5. **What repeats is counted**, not written again: first time, then every so many, with the count.
6. **What is dropped is counted** too, and says so.
7. **No names**: no titles, files, networks, passwords, device names, addresses, accounts, serial numbers. Another
   maker's app writes what it likes, so its output stays out of reports and only its end goes in.
8. **It costs nothing asleep.** No periodic write only for the log; a value is sampled where something else wakes.

`tests/test_logging_standard.py` holds rules 3 and 4 and the table below.

## Journals on /data

| Journal | Written by | What it answers |
| --- | --- | --- |
| `power-journal.jsonl` | power daemon | Sleep, wake, charging, power-off, with reasons |
| `sleep-diagnostics.jsonl` | power daemon | What kept the player awake |
| `bluetooth-journal.jsonl` | `y2-radiod` | Connections, disconnects and whose side, codecs, recovery |
| `wifi-journal.jsonl` | connectivity supervisor | Repairs, renewals, the network's answers |
| `usb-journal.jsonl` | service daemon | USB that did not start, a responder that ended, failed copies |
| `update-journal.jsonl` | the report job | Every state an update went through, with the reason of a failure |
| `program-exits.jsonl` | session daemon | How the home and each app ended: reason, status or signal, memory left, OOM kills |
| `service-*-exits.jsonl` | `platform-supervise` | How a service ended, with its last output beside it |

State kept beside them: `sd-admissions.json` (why a card was refused, in the checker's words without a name),
`energy.json`, `previous-boot-evidence.json`, `/data/updates/state.json`, `incident-last.json`.

## The kernel

- `/sys/fs/pstore` keeps the end of the last start's kernel log **with every level**, also those the console does not
  show (patches 0073-0075). Before, 162 of 214 unclean restarts left nothing there.
- A task stuck for two minutes and a stalled workqueue are logged (`DETECT_HUNG_TASK`, `WQ_WATCHDOG`); neither
  restarts the player.
- Drivers write changes, not readings: the display's scan state only when it is not healthy, the charger every ten
  minutes, a pin only when it changes.
- `/data/logs/system.log` holds two files of 1 MiB.

## From a problem to its report

- **Automatic:** the triggers in [error-reports.md](design/error-reports.md#when-a-report-is-made). One that fires
  while no report can be made waits and is tried again.
- **By the owner:** *Mark a Problem* on a button notes the moment; *Send Report Now* asks what went wrong.
- **In an issue:** the report's code (its first eight characters) and the Install ID.
- **For the maintainer:** `tools/reports/summary.py --groups` puts equal reports on one line, newest first.
